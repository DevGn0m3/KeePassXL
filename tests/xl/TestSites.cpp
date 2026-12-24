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

#include "core/CustomData.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "crypto/Crypto.h"
#include "keeshare/KeeShare.h"
#include "xl/SiteChecker.h"
#include "xl/SitesPage.h"

#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTreeWidget>

Q_DECLARE_METATYPE(SiteFacts)

namespace
{
    const QByteArray Bootstrap = R"({"services":[
        [["com","net"],["https://registry.test/com/"]],
        [["ar"],["http://insecure.test/","https://registry.test/ar"]]]})";

    QByteArray registered(const char* date)
    {
        return QByteArray(R"({"events":[{"eventAction":"last changed","eventDate":"2026-01-01T00:00:00Z"},)")
               + R"({"eventAction":"registration","eventDate":")" + date + R"(T10:00:00Z"}]})";
    }
} // namespace

/// The internet of these tests
class FakeChecker : public SiteChecker
{
public:
    FakeChecker()
    {
        m_pause = 1;
        pages["https://data.iana.org/rdap/dns.json"] = {200, false, {}, Bootstrap};
    }

    QSet<QString> hosts;
    QHash<QString, Answer> pages;
    QStringList asked;

    void addSite(const QString& host, int status = 200, const QByteArray& body = "hello", const QString& to = {})
    {
        hosts << host;
        pages["https://" + host + "/"] = {status, false, QUrl(to), body};
    }

    bool mayFollow(const QUrl& from, const QUrl& to) const override
    {
        return to.host() == "127.0.0.1" || SiteChecker::mayFollow(from, to);
    }

    void fetchForReal(const QUrl& url, qint64 maxSize, const FetchDone& done)
    {
        SiteChecker::fetch(url, maxSize, done);
    }
    using SiteChecker::Answer;

protected:
    void lookup(const QString& host, const LookupDone& done) override
    {
        QTimer::singleShot(0, this, [=, this] { done(hosts.contains(host)); });
    }
    void fetch(const QUrl& url, qint64, const FetchDone& done) override
    {
        asked << url.toString();
        auto answer = pages.value(url.toString());
        if (answer.url.isEmpty()) {
            answer.url = url;
        }
        QTimer::singleShot(0, this, [=] { done(answer); });
    }
};

class TestSites : public QObject
{
    Q_OBJECT

private:
    QSharedPointer<Database> m_db;

    Entry* add(const QString& title, const QString& url, int year = 2015, const QString& password = "one")
    {
        auto* entry = new Entry();
        entry->setUuid(QUuid::createUuid());
        entry->setTitle(title);
        entry->setUsername("fede");
        entry->setPassword(password);
        entry->setUrl(url);
        entry->setGroup(m_db->rootGroup());
        auto times = entry->timeInfo();
        times.setCreationTime(QDateTime({year, 6, 1}, {12, 0}, Qt::UTC));
        entry->setTimeInfo(times);
        return entry;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        KeeShare::init(this);
        qRegisterMetaType<SiteFacts>();
    }

    void init()
    {
        m_db = QSharedPointer<Database>::create();
    }

    void testPublicHosts()
    {
        for (const auto* host : {"site.com", "mail.site.com.ar", "münchen.de"}) {
            QVERIFY2(SiteChecker::isPublic(host), host);
        }
        for (const auto* host :
             {"localhost", "router", "192.168.0.1", "[::1]", "nas.local", "x.onion", "*.site.com", "a.home.arpa", ""}) {
            QVERIFY2(!SiteChecker::isPublic(host), host);
        }
    }

    void testRegistry()
    {
        const auto bootstrap = QJsonDocument::fromJson(Bootstrap);
        QCOMPARE(SiteChecker::registryOf(bootstrap, "site.com"), QString("https://registry.test/com/"));
        QCOMPARE(SiteChecker::registryOf(bootstrap, "site.com.ar"), QString("https://registry.test/ar/"));
        QCOMPARE(SiteChecker::registryOf(bootstrap, "site.xyz"), QString());
        QCOMPARE(SiteChecker::registryOf({}, "site.com"), QString());
        QCOMPARE(SiteChecker::registrationDate(QJsonDocument::fromJson(registered("2019-05-04"))),
                 QDate(2019, 5, 4));
        QVERIFY(!SiteChecker::registrationDate({}).isValid());
    }

    void testParked()
    {
        QVERIFY(SiteChecker::looksParked(QUrl("https://www.hugedomains.com/x"), ""));
        QVERIFY(SiteChecker::looksParked(QUrl("https://site.com"), "<h1>This Domain is for SALE</h1>"));
        QVERIFY(!SiteChecker::looksParked(QUrl("https://site.com"), "<h1>Cars for sale</h1>"));
    }

    // An old site could otherwise use this computer to reach the router
    void testRedirections()
    {
        FakeChecker checker;
        const QUrl secure("https://old.com/"), insecure("http://old.com/");
        QVERIFY(checker.mayFollow(secure, QUrl("https://www.new.com/")));
        QVERIFY(checker.mayFollow(insecure, QUrl("http://new.com/")));
        QVERIFY(!checker.mayFollow(secure, QUrl("http://new.com/")));
        for (const auto* url : {"http://192.168.0.1/reboot", "https://10.0.0.1/", "http://router/", "http://localhost/",
                                "file:///etc/passwd", "http://[::1]/", "http://nas.local/"}) {
            QVERIFY2(!checker.mayFollow(insecure, QUrl(url)), url);
        }
    }

    void testVerdicts()
    {
        const QDateTime saved({2020, 1, 1}, {0, 0}, Qt::UTC);
        SiteFacts facts;
        QCOMPARE(SiteVerdict::of(facts, saved).status, SiteVerdict::Gone);
        facts.domainExists = true;
        QCOMPARE(SiteVerdict::of(facts, saved).status, SiteVerdict::Review);
        facts.hostExists = true;
        QCOMPARE(SiteVerdict::of(facts, saved).reasons, int(SiteVerdict::NoAnswer));

        // It answers, even if it doesn't like programs
        for (const auto status : {200, 401, 403, 405, 429, 503}) {
            facts.status = status;
            QCOMPARE(SiteVerdict::of(facts, saved).status, SiteVerdict::Working);
        }
        facts.status = 404;
        QCOMPARE(SiteVerdict::of(facts, saved).status, SiteVerdict::Review);
        facts.status = 200;

        facts.registered = {2010, 1, 1};
        QCOMPARE(SiteVerdict::of(facts, saved).status, SiteVerdict::Working);
        facts.registered = {2020, 1, 2}; // the same day somewhere else
        QCOMPARE(SiteVerdict::of(facts, saved).status, SiteVerdict::Working);
        facts.registered = {2023, 1, 1};
        QCOMPARE(SiteVerdict::of(facts, saved).status, SiteVerdict::Suspicious);
        QCOMPARE(SiteVerdict::of(facts, saved).reasons, int(SiteVerdict::NewOwner));
    }

    void testCheck()
    {
        FakeChecker checker;
        checker.addSite("good.com");
        checker.pages["https://registry.test/com/domain/good.com"] = {200, false, {}, registered("2001-01-01")};
        checker.addSite("sold.com");
        checker.pages["https://registry.test/com/domain/sold.com"] = {200, false, {}, registered("2024-01-01")};
        checker.addSite("moved.com", 200, "hi", "https://www.other.com/welcome");
        checker.hosts << "plain.com" << "www.onlywww.com" << "expired.com" << "big.com";
        checker.pages["http://plain.com/"] = {200, false, {}, "hi"};
        checker.pages["https://www.onlywww.com/"] = {200, false, {}, "hi"};
        checker.pages["https://expired.com/"] = {0, true, {}, {}};
        checker.pages["https://registry.test/com/domain/free.com"] = {404, false, {}, {}};

        QHash<QString, SiteFacts> facts;
        connect(&checker, &SiteChecker::checked, this, [&](const SiteFacts& f) { facts[f.host] = f; });
        QSignalSpy finished(&checker, &SiteChecker::finished);
        checker.start({"good.com",
                       "sold.com",
                       "moved.com",
                       "plain.com",
                       "onlywww.com",
                       "expired.com",
                       "free.com",
                       "old.big.com",
                       "192.168.0.1"});
        QVERIFY(finished.wait(5000));
        QCOMPARE(facts.size(), 8);
        QVERIFY(!checker.isRunning());

        QCOMPARE(facts["good.com"].registered, QDate(2001, 1, 1));
        QCOMPARE(facts["good.com"].status, 200);
        QVERIFY(facts["good.com"].redirectedTo.isEmpty());
        QCOMPARE(facts["sold.com"].registered, QDate(2024, 1, 1));
        QCOMPARE(facts["moved.com"].redirectedTo, QString("other.com"));
        QCOMPARE(facts["plain.com"].status, 200);
        QCOMPARE(facts["onlywww.com"].status, 200);
        QVERIFY(facts["expired.com"].badCertificate);
        QVERIFY(!checker.asked.contains("http://expired.com/"));
        QVERIFY(facts["free.com"].unregistered && !facts["free.com"].hostExists);
        QVERIFY(!facts["old.big.com"].hostExists && facts["old.big.com"].domainExists);

        // Nothing but the name of each site
        for (const auto& url : asConst(checker.asked)) {
            QVERIFY2(QUrl(url).path() == "/" || url.startsWith("https://registry.test/")
                         || url.startsWith("https://data.iana.org/"),
                     qPrintable(url));
        }
    }

    void testOffline()
    {
        FakeChecker checker;
        checker.pages.clear();
        QSignalSpy offline(&checker, &SiteChecker::offline);
        QSignalSpy checked(&checker, &SiteChecker::checked);
        checker.start({"site.com"});
        QVERIFY(offline.wait(2000));
        QVERIFY(!checker.isRunning());
        QCOMPARE(checked.size(), 0);
    }

    void testStop()
    {
        FakeChecker checker;
        checker.addSite("a.com");
        QSignalSpy checked(&checker, &SiteChecker::checked);
        checker.start({"a.com"});
        checker.stop();
        QTest::qWait(50);
        QCOMPARE(checked.size(), 0);
    }

    // The real requests, against a server of this test
    void testRequests()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QByteArray received;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&received, socket] {
                const auto request = socket->readAll();
                received += request;
                if (request.startsWith("GET /router")) {
                    socket->write("HTTP/1.1 302 Found\r\nLocation: http://192.168.0.1/reboot\r\n"
                                  "Connection: close\r\nContent-Length: 0\r\n\r\n");
                    socket->disconnectFromHost();
                } else if (request.startsWith("GET /start")) {
                    socket->write("HTTP/1.1 302 Found\r\nSet-Cookie: id=1\r\nLocation: /end\r\nContent-Length: 0\r\n\r\n");
                } else {
                    socket->write("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n" + QByteArray(300000, 'x'));
                    socket->disconnectFromHost();
                }
            });
        });
        FakeChecker checker;
        FakeChecker::Answer answer;
        bool done = false;
        const QString base = QString("http://127.0.0.1:%1").arg(server.serverPort());
        checker.fetchForReal(QUrl(base + "/start"), 1000, [&](const auto& a) {
            answer = a;
            done = true;
        });
        QTRY_VERIFY(done);
        QCOMPARE(answer.status, 403);
        QCOMPARE(answer.url, QUrl(base + "/end"));
        QCOMPARE(answer.body.size(), 1000);
        QVERIFY(!received.contains("Cookie"));
        QVERIFY(!received.contains("Referer"));

        // Not followed, but there is a site
        done = false;
        checker.fetchForReal(QUrl(base + "/router"), 1000, [&](const auto& a) {
            answer = a;
            done = true;
        });
        QTRY_VERIFY(done);
        QCOMPARE(answer.status, 302);
        QCOMPARE(answer.url, QUrl(base + "/router"));

        // Nobody there
        const auto port = server.serverPort();
        server.close();
        done = false;
        checker.fetchForReal(QUrl(QString("http://127.0.0.1:%1/").arg(port)), 1000, [&](const auto& a) {
            answer = a;
            done = true;
        });
        QTRY_VERIFY(done);
        QCOMPARE(answer.status, 0);
    }

    void testReport()
    {
        auto* checker = new FakeChecker();
        checker->addSite("good.com");
        checker->addSite("sold.com");
        checker->pages["https://registry.test/com/domain/sold.com"] = {200, false, {}, registered("2024-01-01")};
        checker->addSite("broken.com", 500);
        checker->addSite("broken2.com", 500);
        add("Good", "https://good.com/login?token=secret");
        add("Sold", "https://sold.com");
        auto* gone = add("Gone", "https://gone.com");
        auto* broken = add("A", "https://broken.com");
        add("B", "https://broken2.com");
        add("Router", "http://192.168.0.1");
        add("App", "android://x@com.site.app/");

        SitesWidget widget(checker);
        widget.setDatabase(m_db);
        widget.show();
        auto* tree = widget.findChild<QTreeWidget*>();
        auto* start = widget.findChild<QPushButton*>("startButton");
        QTRY_VERIFY(start->isEnabled());
        // Nothing is asked until the user says so
        QVERIFY(checker->asked.isEmpty());
        start->click();
        QTRY_VERIFY(!checker->isRunning() && tree->topLevelItemCount() == 4);
        QCOMPARE(tree->topLevelItem(0)->child(0)->text(0), QString("Gone"));
        QCOMPARE(tree->topLevelItem(1)->child(0)->text(0), QString("Sold"));
        QCOMPARE(tree->topLevelItem(2)->childCount(), 2);
        QCOMPARE(tree->topLevelItem(3)->child(0)->text(0), QString("Good"));

        // It is dangerous to look for the "change password" page of whoever has it now
        tree->setCurrentItem(tree->topLevelItem(1)->child(0));
        QVERIFY(!widget.findChild<QPushButton*>("changeButton")->isEnabled());
        QVERIFY(widget.findChild<QLabel*>("sitesDetails")->text().contains("someone else"));

        tree->setCurrentItem(tree->topLevelItem(2)->child(0));
        widget.findChild<QPushButton*>("workingButton")->click();
        QVERIFY(broken->customData()->contains("KPXL_AccountChecked"));
        QCOMPARE(tree->topLevelItemCount(), 5);
        QVERIFY(!tree->selectedItems().isEmpty());
        QCOMPARE(tree->selectedItems().first()->text(0), QString("B"));

        tree->setCurrentItem(tree->topLevelItem(0)->child(0));
        QVERIFY(!widget.findChild<QPushButton*>("openButton")->isEnabled());
        widget.findChild<QPushButton*>("closedButton")->click();
        QVERIFY(gone->isRecycled());
        QCOMPARE(tree->topLevelItemCount(), 4);

        widget.hide();
        QCOMPARE(tree->topLevelItemCount(), 0);
    }

    // Only by hand: KPXL_TEST_SITES="site.com,other.com" testxlsites testInternet
    void testInternet()
    {
        const auto hosts = qEnvironmentVariable("KPXL_TEST_SITES").split(',', Qt::SkipEmptyParts);
        if (hosts.isEmpty()) {
            QSKIP("Needs a connection");
        }
        SiteChecker checker;
        connect(&checker, &SiteChecker::checked, this, [](const SiteFacts& f) {
            const auto verdict = SiteVerdict::of(f, QDateTime({2015, 1, 1}, {0, 0}, Qt::UTC));
            qInfo().noquote() << f.host << "status" << f.status << "registered" << f.registered.toString(Qt::ISODate)
                              << "exists" << f.hostExists << f.domainExists << "unregistered" << f.unregistered
                              << "parked" << f.parked << "certificate" << !f.badCertificate << "to" << f.redirectedTo
                              << "verdict" << verdict.status << verdict.reasons;
        });
        QSignalSpy finished(&checker, &SiteChecker::finished);
        checker.start(hosts);
        QVERIFY(finished.wait(120000));
    }
};

QTEST_MAIN(TestSites)
#include "TestSites.moc"
