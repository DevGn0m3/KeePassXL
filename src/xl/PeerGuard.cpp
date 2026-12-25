/*
 *  Copyright (C) 2026 KeePassXL Team
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "PeerGuard.h"

#include "browser/BrowserSettings.h"
#include "browser/BrowserShared.h"
#include "core/Config.h"

#include <QCheckBox>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QLabel>
#include <QLocalSocket>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QVBoxLayout>

namespace
{
    const QString EnabledKey = QStringLiteral("Browser/VerifyPrograms");
    const QString PreferKey = QStringLiteral("Browser/PreferKeePassXL");
    const QString AllowedKey = QStringLiteral("Browser/AllowedPrograms");

    // Limits what a program can do by connecting over and over
    constexpr int MaxQuestions = 3;
    constexpr int MaxWaiting = 10;

    QSettings& settings()
    {
        static QString path;
        static QScopedPointer<QSettings> instance;
        const auto current = QFileInfo(config()->getFileName()).absolutePath() + "/keepassxl-extras.ini";
        if (!instance || path != current) {
            path = current;
            instance.reset(new QSettings(path, QSettings::IniFormat));
        }
        return *instance;
    }

    void askUser(const PeerIdentity& peer, const PeerGuard::Answer& answer)
    {
        auto* box = new QMessageBox();
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setObjectName("peerGuardQuestion");
        box->setWindowFlag(Qt::WindowStaysOnTopHint);
        box->setIcon(QMessageBox::Warning);
        box->setTextFormat(Qt::PlainText);
        box->setWindowTitle(PeerGuard::tr("KeePassXL - Browser connection"));

        QStringList details;
        if (peer.isIdentified()) {
            box->setText(PeerGuard::tr("\"%1\" wants to connect as a browser. Do you want to allow it?")
                             .arg(QFileInfo(peer.launcherPath).fileName()));
            details << PeerGuard::tr("Program: %1").arg(QDir::toNativeSeparators(peer.launcherPath));
            if (!peer.launcherSigner.isEmpty()) {
                details << PeerGuard::tr("Signed by: %1").arg(peer.launcherSigner);
            }
            if (!peer.launcherProtected) {
                details << PeerGuard::tr("It is in a folder that other programs can change.");
            }
        } else {
            box->setText(PeerGuard::tr("A program that could not be identified wants to connect as a browser. "
                                       "Do you want to allow it?"));
        }
        if (!peer.genuineProxy) {
            details << PeerGuard::tr("It is not using KeePassXL's proxy: %1")
                           .arg(peer.proxyPath.isEmpty() ? PeerGuard::tr("unknown")
                                                         : QDir::toNativeSeparators(peer.proxyPath));
        }
        details << PeerGuard::tr("Block it if you have not just opened a browser.");
        box->setInformativeText(details.join('\n'));

        auto* block = box->addButton(PeerGuard::tr("Block"), QMessageBox::RejectRole);
        auto* once = box->addButton(PeerGuard::tr("Allow this time"), QMessageBox::AcceptRole);
        auto* always = peer.canBeRemembered() ? box->addButton(PeerGuard::tr("Always allow"), QMessageBox::AcceptRole)
                                              : nullptr;
        box->setDefaultButton(block);
        box->setEscapeButton(block);
        QObject::connect(box, &QMessageBox::finished, box, [box, once, always, answer] {
            const auto* clicked = box->clickedButton();
            if (always && clicked == always) {
                answer(PeerGuard::Decision::AllowAlways);
            } else {
                answer(clicked == once ? PeerGuard::Decision::AllowOnce : PeerGuard::Decision::Block);
            }
        });
        box->show();
        box->raise();
        box->activateWindow();
    }
} // namespace

PeerGuard::PeerGuard(QObject* parent)
    : QObject(parent)
    , m_ask(askUser)
{
}

void PeerGuard::setAskFunction(const AskFunction& ask)
{
    m_ask = ask;
}

void PeerGuard::check(QLocalSocket* socket, const std::function<void()>& accepted)
{
    if (!isEnabled()) {
        accepted();
        return;
    }
    check(socket, PeerIdentity::of(socket, browserSettings()->proxyLocation()), accepted);
}

void PeerGuard::check(QLocalSocket* socket, const PeerIdentity& peer, const std::function<void()>& accepted)
{
    if (m_forgotten != s_forgotten) {
        m_forgotten = s_forgotten;
        m_allowed.clear();
    }
    const auto key = peer.trustKey();
    if (!peer.supported || peer.isKnownBrowser() || m_allowed.contains(key)
        || (peer.canBeRemembered() && allowedPeers().contains(key))) {
        accepted();
        return;
    }

    const bool asking = m_pending.contains(key);
    if (m_blocked.contains(key) || (!asking && m_pending.size() >= MaxQuestions)
        || m_pending.value(key).size() >= MaxWaiting) {
        reject(socket);
        return;
    }

    // Nothing is read while waiting, so don't let it pile up
    socket->setReadBufferSize(BrowserShared::SOCKET_BUFFER_SIZE);
    m_pending[key].append({socket, accepted});
    if (!asking) {
        const QPointer<PeerGuard> guard(this);
        m_ask(peer, [guard, peer](Decision decision) {
            if (guard) {
                guard->resolve(peer, decision);
            }
        });
    }
}

void PeerGuard::resolve(const PeerIdentity& peer, Decision decision)
{
    const auto key = peer.trustKey();
    if (decision == Decision::Block) {
        m_blocked.insert(key);
    } else if (peer.canBeRemembered()) {
        m_allowed.insert(key);
    }
    if (decision == Decision::AllowAlways && peer.canBeRemembered()) {
        auto allowed = allowedPeers();
        if (!allowed.contains(key)) {
            settings().setValue(AllowedKey, allowed << key);
        }
    }

    const auto requests = m_pending.take(key);
    for (const auto& request : requests) {
        if (!request.socket || request.socket->state() != QLocalSocket::ConnectedState) {
            continue;
        }
        if (decision == Decision::Block) {
            reject(request.socket);
        } else {
            request.accepted();
        }
    }
}

void PeerGuard::reject(QLocalSocket* socket)
{
    socket->abort();
    socket->deleteLater();
}

bool PeerGuard::isEnabled()
{
    return settings().value(EnabledKey, true).toBool();
}

void PeerGuard::setEnabled(bool enabled)
{
    settings().setValue(EnabledKey, enabled);
}

bool PeerGuard::prefersKeePassXL()
{
    return settings().value(PreferKey, false).toBool();
}

QStringList PeerGuard::allowedPeers()
{
    return settings().value(AllowedKey).toStringList();
}

void PeerGuard::forgetAllowedPeers()
{
    settings().remove(AllowedKey);
    ++s_forgotten;
}

// Which extension to use, and where to get it
void PeerGuard::describeExtension(QLabel* label)
{
    label->setWordWrap(true);
    label->setText(tr("KeePassXL needs its extension, KeePassXL-Browser. Download it for Chrome, Edge, Brave, Vivaldi, "
                      "Chromium or Firefox <a href=\"%1\">here</a>. The official KeePassXC-Browser also works, without "
                      "the post-quantum channel.")
                       .arg("https://github.com/DevGn0m3/KeePassXL/releases"));
}

void PeerGuard::addSettings(QWidget* page)
{
    auto* tabs = page->findChild<QTabWidget*>("tabWidget");
    auto* layout = tabs ? qobject_cast<QVBoxLayout*>(tabs->widget(tabs->count() - 1)->layout()) : nullptr;
    if (!layout) {
        return;
    }

    auto* group = new QGroupBox(tr("Connected programs"), page);
    auto* verify = new QCheckBox(tr("Ask before an unknown program connects as a browser"), group);
    verify->setObjectName("checkVerifyPrograms");
    verify->setChecked(isEnabled());
    connect(verify, &QCheckBox::toggled, group, [](bool checked) { setEnabled(checked); });

    auto* forget = new QPushButton(group);
    forget->setObjectName("buttonForgetPrograms");
    auto update = [forget] {
        const auto count = allowedPeers().size();
        forget->setText(tr("Forget allowed programs (%1)").arg(count));
        forget->setEnabled(count > 0);
    };
    connect(forget, &QPushButton::clicked, group, [update] {
        forgetAllowedPeers();
        update();
    });
    update();

    auto* prefer = new QCheckBox(tr("Use KeePassXL with the official extension even if KeePassXC is installed"), group);
    prefer->setObjectName("checkPreferKeePassXL");
    prefer->setToolTip(tr("The official KeePassXC-Browser extension can only talk to one of the two programs"));
    prefer->setChecked(prefersKeePassXL());
    connect(prefer, &QCheckBox::toggled, group, [](bool checked) { settings().setValue(PreferKey, checked); });

    auto* content = new QVBoxLayout(group);
    content->addWidget(prefer);
    content->addWidget(verify);
    content->addWidget(forget, 0, Qt::AlignLeft);
    // Before the spacer that ends the page
    layout->insertWidget(layout->count() - 1, group);
}
