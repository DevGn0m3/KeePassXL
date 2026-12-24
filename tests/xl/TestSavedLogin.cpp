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

#include "browser/BrowserService.h"
#include "core/CustomData.h"
#include "core/Database.h"
#include "core/Group.h"
#include "crypto/Crypto.h"
#include "xl/SavedLogin.h"

#include <QTest>

class TestSavedLogin : public QObject
{
    Q_OBJECT

private:
    QSharedPointer<Database> m_db;
    Entry* m_entry = nullptr;

    SavedLogin find(const QString& url, const QString& user = "fede", const QString& password = "one")
    {
        return SavedLogin::find(m_db.data(), {"browser"}, url, user, password);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
    }

    void init()
    {
        m_db = QSharedPointer<Database>::create();
        m_entry = new Entry();
        m_entry->setUuid(QUuid::createUuid());
        m_entry->setUrl("https://mail.site.com");
        m_entry->setUsername("Fede");
        m_entry->setPassword("one");
        m_entry->setGroup(m_db->rootGroup());
    }

    void testFind()
    {
        QCOMPARE(find("https://mail.site.com/login").status, SavedLogin::Saved);
        QCOMPARE(find("https://eu.mail.site.com").status, SavedLogin::Saved);
        QCOMPARE(find("https://mail.site.com", "").status, SavedLogin::Saved);
        QCOMPARE(find("https://mail.site.com", "ana").status, SavedLogin::None);
        QCOMPARE(find("https://mail.site.com", "fede", "two").status, SavedLogin::None);
        QCOMPARE(find("https://mail.site.com", "fede", "").status, SavedLogin::None);
        QCOMPARE(find("https://evilmail.site.com.evil.com").status, SavedLogin::None);
        QCOMPARE(find("https://othersite.com").status, SavedLogin::None);

        const auto found = find("https://accounts.site.com");
        QCOMPARE(found.status, SavedLogin::Elsewhere);
        QCOMPARE(found.site, QString("mail.site.com"));
        QCOMPARE(found.entry, m_entry);
    }

    void testAddSite()
    {
        find("https://accounts.site.com/x?token=1").addSite("https://a:b@accounts.site.com/x?token=1");
        QCOMPARE(m_entry->getAdditionalUrls(), QStringList({"https://accounts.site.com"}));
        QCOMPARE(m_entry->historyItems().size(), 1);
        QCOMPARE(find("https://accounts.site.com").status, SavedLogin::Saved);
    }

    // An address where anybody in the network could get the password
    void testInsecureSite()
    {
        const auto found = find("http://accounts.site.com");
        QCOMPARE(found.status, SavedLogin::Elsewhere);
        QVERIFY(!found.canAddSite("http://accounts.site.com"));
        QVERIFY(found.canAddSite("https://accounts.site.com"));
        QVERIFY(!find("https://mail.site.com").canAddSite("https://mail.site.com"));
        m_entry->setUrl("http://mail.site.com");
        QVERIFY(find("http://accounts.site.com").canAddSite("http://accounts.site.com"));
    }

    // Nobody can try passwords by asking whether they are stored
    void testLimit()
    {
        for (int i = 0; i < SavedLogin::MaxMisses; ++i) {
            QVERIFY(SavedLogin::mayAsk());
            SavedLogin::countMiss();
        }
        QVERIFY(!SavedLogin::mayAsk());
    }

    void testApp()
    {
        m_entry->setUrl("android://x==@com.site.app/");
        m_entry->setTitle("Site");
        QCOMPARE(find("https://site.com").status, SavedLogin::Elsewhere);
        QCOMPARE(find("https://site.com").site, QString("Site"));
    }

    // The browser learns nothing about the entries that are kept from it
    void testHidden()
    {
        m_entry->customData()->set(BrowserService::OPTION_HIDE_ENTRY, TRUE_STR);
        QCOMPARE(find("https://mail.site.com").status, SavedLogin::None);
        m_entry->customData()->remove(BrowserService::OPTION_HIDE_ENTRY);

        auto* group = m_db->rootGroup();
        group->customData()->set(BrowserService::OPTION_RESTRICT_KEY, "other");
        QCOMPARE(find("https://mail.site.com").status, SavedLogin::None);
        group->customData()->set(BrowserService::OPTION_RESTRICT_KEY, "browser");
        QCOMPARE(find("https://mail.site.com").status, SavedLogin::Saved);

        m_db->recycleEntry(m_entry);
        QCOMPARE(find("https://mail.site.com").status, SavedLogin::None);
    }
};

QTEST_GUILESS_MAIN(TestSavedLogin)
#include "TestSavedLogin.moc"
