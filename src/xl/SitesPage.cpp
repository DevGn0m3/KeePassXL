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

#include "SitesPage.h"

#include "core/Clock.h"
#include "core/CustomData.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "core/PasswordHealth.h"
#include "gui/Icons.h"
#include "gui/MessageBox.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    enum Column
    {
        TitleColumn,
        UserColumn,
        SiteColumn,
        SavedColumn,
        RegisteredColumn,
        ColumnCount
    };
    enum Role
    {
        UuidRole = Qt::UserRole,
        HostRole
    };
    const QString WorkingKey = QStringLiteral("KPXL_AccountChecked");

    // An import sets new dates, but the history may have older ones
    QDateTime savedSince(const Entry* entry)
    {
        auto oldest = qMin(entry->timeInfo().creationTime(), entry->timeInfo().lastModificationTime());
        for (const auto* item : entry->historyItems()) {
            oldest = qMin(oldest, item->timeInfo().lastModificationTime());
        }
        return oldest;
    }

    // Since when the current password is in use
    QDateTime passwordSince(const Entry* entry)
    {
        auto since = entry->timeInfo().lastModificationTime();
        const auto history = entry->historyItems();
        for (auto it = history.crbegin(); it != history.crend(); ++it) {
            if ((*it)->password() != entry->password()) {
                break;
            }
            since = qMin(since, (*it)->timeInfo().lastModificationTime());
        }
        return since;
    }

    QString hostOf(const QString& url)
    {
        const auto text = url.trimmed().remove('"');
        const auto parsed = text.contains(QLatin1String("://")) ? QUrl(text) : QUrl(QStringLiteral("https://") + text);
        if (parsed.scheme() != QLatin1String("http") && parsed.scheme() != QLatin1String("https")) {
            return {};
        }
        auto host = parsed.host().toLower();
        if (host.startsWith(QLatin1String("www.")) && host.count('.') > 1) {
            host.remove(0, 4);
        }
        return SiteChecker::isPublic(host) ? host : QString();
    }

    QString shortDate(const QDate& date)
    {
        return QLocale().toString(date, QLocale::ShortFormat);
    }
} // namespace

SitesWidget::SitesWidget(SiteChecker* checker, QWidget* parent)
    : QWidget(parent)
    , m_checker(checker)
    , m_summary(new QLabel(this))
    , m_progress(new QProgressBar(this))
    , m_start(new QPushButton(this))
    , m_tree(new QTreeWidget(this))
    , m_details(new QLabel(this))
    , m_open(new QPushButton(tr("Open the site"), this))
    , m_working(new QPushButton(tr("It works"), this))
    , m_change(new QPushButton(tr("Change the password"), this))
    , m_closed(new QPushButton(tr("Account closed"), this))
{
    setObjectName("sitesWidget");
    m_checker->setParent(this);
    m_summary->setObjectName("sitesSummary");
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::PlainText);
    m_start->setObjectName("startButton");
    m_progress->setTextVisible(false);
    m_progress->setMaximumHeight(6);

    m_tree->setObjectName("sitesTree");
    m_tree->setHeaderLabels(
        {tr("Title"), tr("Username"), tr("Site"), tr("Saved since"), tr("Domain registered")});
    m_tree->setUniformRowHeights(true);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setExpandsOnDoubleClick(false);
    m_tree->header()->setStretchLastSection(false);
    for (int column = 0; column < ColumnCount; ++column) {
        m_tree->header()->setSectionResizeMode(
            column, column >= SavedColumn ? QHeaderView::ResizeToContents : QHeaderView::Stretch);
    }

    m_details->setObjectName("sitesDetails");
    m_details->setWordWrap(true);
    m_details->setTextFormat(Qt::PlainText);
    m_details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_details->setMinimumHeight(m_details->fontMetrics().lineSpacing() * 4);

    m_open->setObjectName("openButton");
    m_working->setObjectName("workingButton");
    m_change->setObjectName("changeButton");
    m_closed->setObjectName("closedButton");
    m_working->setToolTip(tr("Remember today's date, and go to the next one"));
    m_change->setToolTip(tr("Tag the entry, open the site's page for it and go to the next one"));
    m_closed->setToolTip(tr("Move the entry to the recycle bin, and go to the next one"));

    auto* top = new QHBoxLayout();
    top->addWidget(m_summary, 1);
    top->addWidget(m_start);
    auto* buttons = new QHBoxLayout();
    buttons->addWidget(m_open);
    buttons->addStretch();
    buttons->addWidget(m_closed);
    buttons->addWidget(m_change);
    buttons->addWidget(m_working);
    auto* layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(m_progress);
    layout->addWidget(m_tree, 1);
    layout->addWidget(m_details);
    layout->addLayout(buttons);

    connect(m_start, &QPushButton::clicked, this, &SitesWidget::toggle);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &SitesWidget::updateDetails);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) {
        if (auto* entry = entryOf(item)) {
            emit entryActivated(entry);
        }
    });
    connect(m_open, &QPushButton::clicked, this, &SitesWidget::openSite);
    connect(m_working, &QPushButton::clicked, this, &SitesWidget::markWorking);
    connect(m_change, &QPushButton::clicked, this, &SitesWidget::markForChange);
    connect(m_closed, &QPushButton::clicked, this, &SitesWidget::closeAccount);
    connect(m_checker, &SiteChecker::checked, this, &SitesWidget::add);
    connect(m_checker, &SiteChecker::finished, this, [this] { refresh(); });
    connect(m_checker, &SiteChecker::offline, this, [this] {
        refresh();
        m_summary->setText(tr("There is no connection, so nothing was checked."));
    });
}

void SitesWidget::setDatabase(const QSharedPointer<Database>& db)
{
    if (m_db.toStrongRef() != db) {
        m_checker->stop();
        m_facts.clear();
    }
    m_db = db;
}

void SitesWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, &SitesWidget::refresh);
}

void SitesWidget::hideEvent(QHideEvent* event)
{
    // The database may be locked while this isn't shown
    m_checker->stop();
    m_tree->clear();
    m_logins.clear();
    QWidget::hideEvent(event);
}

void SitesWidget::collect()
{
    m_logins.clear();
    const auto db = m_db.toStrongRef();
    if (!db) {
        return;
    }
    for (const auto* entry : db->rootGroup()->entriesRecursive()) {
        if (entry->isRecycled()) {
            continue;
        }
        QSet<QString> hosts;
        for (const auto& url : entry->getAllUrls()) {
            const auto host = hostOf(entry->resolveMultiplePlaceholders(url));
            if (!host.isEmpty() && !hosts.contains(host)) {
                hosts << host;
                m_logins << Login{entry->uuid(), host};
            }
        }
    }
}

void SitesWidget::toggle()
{
    if (m_checker->isRunning()) {
        m_checker->stop();
        refresh();
        return;
    }
    collect();
    QStringList hosts;
    for (const auto& login : asConst(m_logins)) {
        if (!hosts.contains(login.host)) {
            hosts << login.host;
        }
    }
    // What was found before stopping isn't asked again, unless it is all there
    QStringList missing;
    for (const auto& host : asConst(hosts)) {
        if (!m_facts.contains(host)) {
            missing << host;
        }
    }
    if (missing.isEmpty()) {
        m_facts.clear();
        missing = hosts;
    }
    m_pending = missing.size();
    m_progress->setRange(0, m_pending);
    m_progress->setValue(0);
    m_checker->start(missing);
    refresh();
}

void SitesWidget::add(const SiteFacts& facts)
{
    m_facts[facts.host] = facts;
    m_progress->setValue(m_progress->value() + 1);
    // Not for each one, because the list would jump all the time
    if (m_progress->value() % 10 == 0) {
        refresh();
    } else {
        m_summary->setText(tr("Checking %1 of %2: %3").arg(m_progress->value()).arg(m_pending).arg(facts.host));
    }
}

void SitesWidget::refresh()
{
    const auto db = m_db.toStrongRef();
    if (!db || !isVisible()) {
        return;
    }
    collect();
    const auto* current = selected();
    const auto currentUuid = current ? current->data(0, UuidRole).toUuid() : QUuid();
    const auto currentHost = current ? current->data(0, HostRole).toString() : QString();
    m_tree->clear();

    // In the order they are shown. The last one is for those confirmed by hand.
    const QStringList names = {tr("They don't exist anymore (%1)"),
                               tr("Suspicious: don't type your password there (%1)"),
                               tr("To review (%1)"),
                               tr("They answer (%1)"),
                               tr("Confirmed by you (%1)")};
    QList<QList<QTreeWidgetItem*>> sections(names.size());
    QTreeWidgetItem* toSelect = nullptr;

    for (const auto& login : asConst(m_logins)) {
        if (!m_facts.contains(login.host)) {
            continue;
        }
        const auto* entry = db->rootGroup()->findEntryByUuid(login.uuid);
        if (!entry) {
            continue;
        }
        const auto& facts = m_facts[login.host];
        const auto since = savedSince(entry);
        const auto verdict = SiteVerdict::of(facts, since);
        auto* item = new QTreeWidgetItem();
        const auto title = entry->resolveMultiplePlaceholders(entry->title()).simplified();
        item->setText(TitleColumn, title.isEmpty() ? login.host : title);
        item->setIcon(TitleColumn, Icons::entryIconPixmap(entry));
        item->setText(UserColumn, entry->resolveMultiplePlaceholders(entry->username()).simplified());
        item->setText(SiteColumn, login.host);
        item->setText(SavedColumn, shortDate(since.toLocalTime().date()));
        item->setText(RegisteredColumn, facts.registered.isValid() ? shortDate(facts.registered) : QString());
        item->setData(0, UuidRole, login.uuid);
        item->setData(0, HostRole, login.host);
        const bool confirmed =
            entry->customData()->contains(WorkingKey) && verdict.status != SiteVerdict::Suspicious;
        sections[confirmed ? names.size() - 1 : static_cast<int>(verdict.status)] << item;
        if (login.uuid == currentUuid && login.host == currentHost) {
            toSelect = item;
        }
    }

    for (int i = 0; i < names.size(); ++i) {
        if (sections[i].isEmpty()) {
            continue;
        }
        auto* section = new QTreeWidgetItem(m_tree);
        section->setText(TitleColumn, names[i].arg(sections[i].size()));
        section->setFirstColumnSpanned(true);
        section->setFlags(Qt::ItemIsEnabled);
        auto font = section->font(0);
        font.setBold(true);
        section->setFont(0, font);
        section->addChildren(sections[i]);
        section->setExpanded(i <= SiteVerdict::Review);
    }
    if (toSelect) {
        m_tree->setCurrentItem(toSelect);
    }

    const bool running = m_checker->isRunning();
    m_progress->setVisible(running);
    m_start->setText(running ? tr("Stop") : m_facts.isEmpty() ? tr("Check the sites") : tr("Check again"));
    QSet<QString> hosts;
    for (const auto& login : asConst(m_logins)) {
        hosts << login.host;
    }
    m_start->setEnabled(running || !hosts.isEmpty());
    if (running) {
        m_summary->setText(tr("Checking %1 of %2: %3").arg(m_progress->value()).arg(m_pending).arg(QString()));
    } else if (m_facts.isEmpty()) {
        m_summary->setText(
            tr("Find out which of your %1 sites still exist and whether their owner changed. It connects to each "
               "one, and to the registry of its domain, without sending your username or password. Your network "
               "and those services can see which sites you ask for.")
                .arg(hosts.size()));
    } else {
        m_summary->setText(tr("Sites checked: %1 of %2").arg(m_facts.size()).arg(hosts.size()));
    }
    updateDetails();
}

QTreeWidgetItem* SitesWidget::selected() const
{
    auto* item = m_tree->selectedItems().value(0);
    return item && item->data(0, UuidRole).isValid() ? item : nullptr;
}

Entry* SitesWidget::entryOf(const QTreeWidgetItem* item) const
{
    const auto db = m_db.toStrongRef();
    return db && item ? db->rootGroup()->findEntryByUuid(item->data(0, UuidRole).toUuid()) : nullptr;
}

void SitesWidget::updateDetails()
{
    updateButtons();
    const auto* item = selected();
    const auto* entry = entryOf(item);
    if (!entry) {
        m_details->setText(m_facts.isEmpty() ? QString()
                                             : tr("Select one to see why it is there. Open it, log in, and say how "
                                                  "it went: the next one is selected for you."));
        return;
    }

    const auto facts = m_facts.value(item->data(0, HostRole).toString());
    const auto reasons = SiteVerdict::of(facts, savedSince(entry)).reasons;
    QStringList lines;
    const auto add = [&](int reason, const QString& text) {
        if (reasons & reason) {
            lines << text;
        }
    };
    add(SiteVerdict::Unregistered,
        tr("Nobody owns %1. Anybody could buy it and receive what is sent there.").arg(facts.domain));
    add(SiteVerdict::NoAddress, tr("%1 has no address on the internet anymore.").arg(facts.domain));
    add(SiteVerdict::HostMissing,
        tr("%1 doesn't exist anymore, but %2 does. The site may have moved.").arg(facts.host, facts.domain));
    add(SiteVerdict::NewOwner,
        tr("The domain was registered on %1, after you saved this login: it may be someone else's.")
            .arg(shortDate(facts.registered)));
    add(SiteVerdict::Parked, tr("The domain is for sale or only has ads."));
    add(SiteVerdict::BadCertificate, tr("Its certificate is not valid."));
    add(SiteVerdict::Redirected, tr("It goes to %1. Check that it is the same company.").arg(facts.redirectedTo));
    add(SiteVerdict::NoAnswer, tr("It doesn't answer."));
    add(SiteVerdict::NotFound, tr("Its home page doesn't exist."));
    add(SiteVerdict::ServerError, tr("It answers with an error (%1).").arg(facts.status));
    if (entry->customData()->contains(WorkingKey)) {
        lines << tr("You confirmed that it worked on %1.")
                     .arg(shortDate(QDate::fromString(entry->customData()->value(WorkingKey), Qt::ISODate)));
    }

    // About the password
    const auto db = m_db.toStrongRef();
    const auto password = entry->resolveMultiplePlaceholders(entry->password());
    int others = 0;
    if (!password.isEmpty()) {
        for (const auto* other : db->rootGroup()->entriesRecursive()) {
            if (other != entry && !other->isRecycled()
                && other->resolveMultiplePlaceholders(other->password()) == password) {
                ++others;
            }
        }
    }
    QStringList about{tr("Password since %1").arg(shortDate(passwordSince(entry).toLocalTime().date()))};
    if (others) {
        about << tr("also used in other entries: %1").arg(others);
    }
    if (!password.isEmpty() && PasswordHealth(password).quality() <= PasswordHealth::Quality::Poor) {
        about << tr("weak");
    }
    lines << about.join(", ");
    m_details->setText(lines.join('\n'));
}

void SitesWidget::updateButtons()
{
    const auto* item = selected();
    const auto* entry = entryOf(item);
    auto status = SiteVerdict::Gone;
    if (entry) {
        status = SiteVerdict::of(m_facts.value(item->data(0, HostRole).toString()), savedSince(entry)).status;
    }
    m_open->setEnabled(entry && status != SiteVerdict::Gone);
    m_working->setEnabled(entry && status != SiteVerdict::Gone);
    m_change->setEnabled(entry && status != SiteVerdict::Gone && status != SiteVerdict::Suspicious);
    m_closed->setEnabled(entry);
}

void SitesWidget::selectNext()
{
    auto* item = selected();
    auto* section = item ? item->parent() : nullptr;
    if (!section) {
        return;
    }
    auto* next = section->child(section->indexOfChild(item) + 1);
    if (!next) {
        next = section->child(section->indexOfChild(item) - 1);
    }
    // The refresh after this keeps the selection
    m_tree->setCurrentItem(next);
}

void SitesWidget::openSite()
{
    const auto* item = selected();
    const auto* entry = entryOf(item);
    if (!entry) {
        return;
    }
    const auto host = item->data(0, HostRole).toString();
    if (SiteVerdict::of(m_facts.value(host), savedSince(entry)).status == SiteVerdict::Suspicious) {
        const auto answer = MessageBox::warning(
            this,
            tr("Suspicious site"),
            tr("%1 may belong to someone else now. You can look at it, but don't type your password there. Open it?")
                .arg(host),
            MessageBox::Yes | MessageBox::Cancel,
            MessageBox::Cancel);
        if (answer != MessageBox::Yes) {
            return;
        }
    }
    // The page that was saved, if it is of this site
    for (const auto& text : entry->getAllUrls()) {
        const QUrl url(entry->resolveMultiplePlaceholders(text).remove('"'));
        if (hostOf(url.toString()) == host) {
            QDesktopServices::openUrl(url);
            return;
        }
    }
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://") + host));
}

void SitesWidget::markWorking()
{
    if (auto* entry = entryOf(selected())) {
        selectNext();
        entry->customData()->set(WorkingKey, Clock::currentDateTimeUtc().date().toString(Qt::ISODate));
        refresh();
    }
}

void SitesWidget::markForChange()
{
    const auto* item = selected();
    if (auto* entry = entryOf(item)) {
        // Many sites take this address to the right page. See RFC 8615.
        const QUrl url(
            QStringLiteral("https://%1/.well-known/change-password").arg(item->data(0, HostRole).toString()));
        selectNext();
        entry->beginUpdate();
        entry->addTag(tr("Change password"));
        entry->endUpdate();
        refresh();
        QDesktopServices::openUrl(url);
    }
}

void SitesWidget::closeAccount()
{
    auto* entry = entryOf(selected());
    const auto db = m_db.toStrongRef();
    if (!entry || !db) {
        return;
    }
    if (!db->metadata()->recycleBinEnabled()) {
        MessageBox::information(
            this,
            tr("Recycle bin"),
            tr("This database has the recycle bin turned off. Turn it on in its settings, so nothing is lost for good."));
        return;
    }
    selectNext();
    db->recycleEntry(entry);
    refresh();
}

void SitesPage::addTo(ReportsDialog* dialog)
{
    const auto page = QSharedPointer<SitesPage>::create();
    dialog->addPage(page);
    QObject::connect(
        page->m_widget, SIGNAL(entryActivated(Entry*)), dialog, SLOT(entryActivationSignalReceived(Entry*)));
}

QString SitesPage::name()
{
    return SitesWidget::tr("Old accounts");
}

QIcon SitesPage::icon()
{
    return icons()->icon("view-history");
}

QWidget* SitesPage::createWidget()
{
    return m_widget;
}

void SitesPage::loadSettings(QWidget*, QSharedPointer<Database> db)
{
    m_widget->setDatabase(db);
}

void SitesPage::saveSettings(QWidget*)
{
}
