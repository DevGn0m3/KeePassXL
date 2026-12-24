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

#include "browser/BrowserHost.h"
#include "browser/BrowserSettingsWidget.h"
#include "browser/BrowserShared.h"
#include "core/Config.h"
#include "crypto/Crypto.h"
#include "gui/Application.h"
#include "xl/PeerGuard.h"

#include <QCheckBox>
#include <QDir>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using Decision = PeerGuard::Decision;

class TestPeerGuard : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QLocalServer m_server;

    static PeerIdentity browser()
    {
        PeerIdentity peer;
        peer.supported = true;
        peer.genuineProxy = true;
        peer.proxyPath = "/opt/keepassxc-proxy";
        peer.launcherProtected = true;
#ifdef Q_OS_WIN
        peer.launcherPath = "C:/Program Files/Mozilla Firefox/firefox.exe";
        peer.launcherSigner = "Mozilla Corporation";
#else
        peer.launcherPath = "/usr/lib/firefox/firefox";
#endif
        return peer;
    }

    static PeerIdentity unknownProgram()
    {
        auto peer = browser();
        peer.launcherPath = "/home/user/tool";
        peer.launcherProtected = false;
        peer.launcherSigner.clear();
        peer.launcherHash = "aa11";
        return peer;
    }

    struct Connection
    {
        QSharedPointer<QLocalSocket> client;
        QPointer<QLocalSocket> server;
    };

    Connection connectClient()
    {
        Connection c;
        c.client.reset(new QLocalSocket());
        c.client->connectToServer(m_server.serverName());
        if (c.client->waitForConnected(2000) && (m_server.hasPendingConnections() || m_server.waitForNewConnection(2000))) {
            c.server = m_server.nextPendingConnection();
        }
        return c;
    }

    static QMessageBox* question()
    {
        for (auto* widget : QApplication::topLevelWidgets()) {
            if (widget->objectName() == "peerGuardQuestion" && widget->isVisible()) {
                return qobject_cast<QMessageBox*>(widget);
            }
        }
        return nullptr;
    }

    static void press(QMessageBox* box, const QString& text)
    {
        for (auto* button : box->buttons()) {
            if (button->text().remove('&') == text) {
                button->click();
                return;
            }
        }
        QFAIL(qPrintable("No button " + text));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        Config::createConfigFromFile(m_dir.filePath("keepassxc.ini"), {});
        QVERIFY(m_server.listen(QString("kpxl-test-%1").arg(QCoreApplication::applicationPid())));
    }

    void cleanup()
    {
        PeerGuard::forgetAllowedPeers();
        PeerGuard::setEnabled(true);
    }

    void testKnownBrowser()
    {
        QVERIFY(browser().isKnownBrowser());

        auto peer = browser();
        peer.genuineProxy = false;
        QVERIFY(!peer.isKnownBrowser());

        peer = browser();
        peer.launcherProtected = false; // a copy named firefox in a writable folder
        QVERIFY(!peer.isKnownBrowser());

        peer = browser();
        peer.launcherPath.replace("firefox", "evil");
        QVERIFY(!peer.isKnownBrowser());

#ifdef Q_OS_WIN
        peer = browser();
        peer.launcherSigner = "Microsoft Corporation"; // another signed program, renamed
        QVERIFY(!peer.isKnownBrowser());
#endif
    }

    void testTrustKeyChangesWithProgram()
    {
        const auto original = unknownProgram();
        auto replaced = original;
        replaced.launcherHash = "bb22";
        QVERIFY(original.trustKey() != replaced.trustKey());

        auto otherProxy = original;
        otherProxy.genuineProxy = false;
        QVERIFY(original.trustKey() != otherProxy.trustKey());
    }

    void testInterpretersAreNotRemembered()
    {
        QVERIFY(unknownProgram().canBeRemembered());
        for (const auto* name : {"python3", "python3.12", "Python.exe", "bash", "node", "powershell.exe"}) {
            auto peer = unknownProgram();
            peer.launcherPath = QString("/usr/bin/%1").arg(name);
            peer.launcherProtected = true;
            QVERIFY2(!peer.canBeRemembered(), name);
        }
        QVERIFY(!PeerIdentity().canBeRemembered());
    }

    void testDecisions()
    {
        int questions = 0;
        int accepted = 0;
        auto decision = Decision::AllowAlways;
        auto newGuard = [&] {
            auto guard = QSharedPointer<PeerGuard>::create();
            guard->setAskFunction([&](const PeerIdentity&, const PeerGuard::Answer& answer) {
                ++questions;
                answer(decision);
            });
            return guard;
        };
        auto tryConnect = [&](PeerGuard* guard, const PeerIdentity& peer) {
            const auto connection = connectClient();
            const int before = accepted;
            guard->check(connection.server, peer, [&] { ++accepted; });
            return accepted > before;
        };

        auto guard = newGuard();
        QVERIFY(tryConnect(guard.data(), browser()));
        QCOMPARE(questions, 0);

        // Always: also remembered by the next run
        QVERIFY(tryConnect(guard.data(), unknownProgram()));
        QVERIFY(tryConnect(guard.data(), unknownProgram()));
        QVERIFY(tryConnect(newGuard().data(), unknownProgram()));
        QCOMPARE(questions, 1);

        // A different program at the same path is asked about again
        auto replaced = unknownProgram();
        replaced.launcherHash = "bb22";
        decision = Decision::Block;
        guard = newGuard();
        QVERIFY(!tryConnect(guard.data(), replaced));
        QVERIFY(!tryConnect(guard.data(), replaced));
        QCOMPARE(questions, 2);

        // Once: only until KeePassXL closes
        decision = Decision::AllowOnce;
        guard = newGuard();
        QVERIFY(tryConnect(guard.data(), replaced));
        QVERIFY(tryConnect(guard.data(), replaced));
        QCOMPARE(questions, 3);
        QVERIFY(tryConnect(newGuard().data(), replaced));
        QCOMPARE(questions, 4);

        // Forgetting them also ends what was allowed until then
        PeerGuard::forgetAllowedPeers();
        QVERIFY(tryConnect(guard.data(), replaced));
        QCOMPARE(questions, 5);

        // Interpreters and unidentified programs are asked about on every connection
        for (auto peer : {unknownProgram(), PeerIdentity()}) {
            peer.supported = true;
            if (!peer.launcherPath.isEmpty()) {
                peer.launcherPath = "/usr/bin/python3";
            }
            decision = Decision::AllowAlways;
            questions = 0;
            guard = newGuard();
            QVERIFY(tryConnect(guard.data(), peer));
            QVERIFY(tryConnect(guard.data(), peer));
            QCOMPARE(questions, 2);
        }
    }

    void testQuestionsAreLimited()
    {
        PeerGuard guard;
        QList<PeerGuard::Answer> answers;
        guard.setAskFunction([&](const PeerIdentity&, const PeerGuard::Answer& answer) { answers << answer; });
        QList<Connection> connections;
        int accepted = 0;
        for (int i = 0; i < 20; ++i) {
            auto peer = unknownProgram();
            peer.launcherHash = QString::number(i);
            connections << connectClient();
            guard.check(connections.last().server, peer, [&] { ++accepted; });
        }
        QCOMPARE(answers.size(), 3);
        QCOMPARE(accepted, 0);
        answers.first()(Decision::AllowOnce);
        QCOMPARE(accepted, 1);
    }

    void testIdentifiesRealProcess()
    {
        const auto connection = connectClient();
        QVERIFY(connection.server);
        const auto self = QCoreApplication::applicationFilePath();
        auto peer = PeerIdentity::of(connection.server, self);
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
        QVERIFY(peer.supported);
        QVERIFY(peer.genuineProxy);
        QCOMPARE(QFileInfo(peer.proxyPath).canonicalFilePath(), QFileInfo(self).canonicalFilePath());
        QVERIFY(!peer.launcherPath.isEmpty());
        QVERIFY(!peer.isKnownBrowser());
        qInfo() << "launched by" << peer.launcherPath << peer.launcherProtected << peer.launcherSigner;
        peer = PeerIdentity::of(connection.server, m_dir.filePath("other"));
        QVERIFY(!peer.genuineProxy);
#else
        QVERIFY(!peer.supported);
#endif
    }

    // Through the real socket: nothing is processed until the user accepts
    void testBrowserHost_data()
    {
        QTest::addColumn<QString>("button");
        QTest::addColumn<int>("messages");
        QTest::newRow("block") << "Block" << 0;
        QTest::newRow("allow") << "Allow this time" << 1;
    }

    void testBrowserHost()
    {
#if !defined(Q_OS_LINUX) && !defined(Q_OS_WIN)
        QSKIP("Not implemented on this platform");
#endif
        QFETCH(QString, button);
        QFETCH(int, messages);

        BrowserHost host;
        QSignalSpy received(&host, &BrowserHost::clientMessageReceived);
        host.start();
        QLocalSocket client;
        client.connectToServer(BrowserShared::localServerPath());
        QVERIFY(client.waitForConnected(2000));
        client.write(R"({"action":"test","clientID":"x"})");
        client.flush();

        QTRY_VERIFY(question());
        QTest::qWait(200);
        QCOMPARE(received.count(), 0);

        press(question(), button);
        if (messages) {
            QTRY_COMPARE(received.count(), messages);
            QCOMPARE(client.state(), QLocalSocket::ConnectedState);
        } else {
            QTRY_COMPARE(client.state(), QLocalSocket::UnconnectedState);
            QCOMPARE(received.count(), 0);
        }
        QTRY_VERIFY(!question());
    }

    void testSettings()
    {
        PeerGuard guard;
        guard.setAskFunction(
            [](const PeerIdentity&, const PeerGuard::Answer& answer) { answer(Decision::AllowAlways); });
        const auto connection = connectClient();
        guard.check(connection.server, unknownProgram(), [] {});
        QCOMPARE(PeerGuard::allowedPeers().size(), 1);

        BrowserSettingsWidget page;
        auto* forget = page.findChild<QPushButton*>("buttonForgetPrograms");
        auto* verify = page.findChild<QCheckBox*>("checkVerifyPrograms");
        QVERIFY(forget);
        QVERIFY(verify && verify->isChecked());
        emit forget->clicked();
        QVERIFY(PeerGuard::allowedPeers().isEmpty());
        verify->setChecked(false);
        QVERIFY(!PeerGuard::isEnabled());
    }
};

int main(int argc, char* argv[])
{
    Application app(argc, argv);
    app.applyTheme();
    TestPeerGuard test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestPeerGuard.moc"
