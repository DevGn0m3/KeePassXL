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

#include "core/Clock.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "core/Totp.h"
#include "crypto/Crypto.h"
#include "keeshare/KeeShare.h"
#include "keeshare/KeeShareSettings.h"
#include "xl/DuplicateFinder.h"
#include "xl/DuplicatesPage.h"

#include <QElapsedTimer>
#include <QPushButton>
#include <QRandomGenerator>
#include <QTest>
#include <QTreeWidget>

class TestDuplicates : public QObject
{
    Q_OBJECT

private:
    QSharedPointer<Database> m_db;

    Entry* add(const QString& url,
               const QString& user = "fede@mail.com",
               const QString& password = "one",
               const QString& title = {})
    {
        auto* entry = new Entry();
        entry->setUuid(QUuid::createUuid());
        entry->setUrl(url);
        entry->setUsername(user);
        entry->setPassword(password);
        entry->setTitle(title);
        entry->setGroup(m_db->rootGroup());
        return entry;
    }

    QList<DuplicateGroup> find() const
    {
        return DuplicateFinder::find(m_db->rootGroup());
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        KeeShare::init(this);
    }

    void init()
    {
        m_db = QSharedPointer<Database>::create();
    }

    void testSites_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("domain");

        QTest::newRow("plain") << "site.com" << "site.com" << "site.com";
        QTest::newRow("page") << "https://www.Site.com/login?a=b" << "site.com" << "site.com";
        QTest::newRow("http") << "http://site.com:80/" << "site.com" << "site.com";
        QTest::newRow("exact") << "\"https://site.com/login\"" << "site.com" << "site.com";
        QTest::newRow("subdomain") << "https://mail.site.com.ar" << "mail.site.com.ar" << "site.com.ar";
        QTest::newRow("wildcard") << "https://*.site.com" << "*.site.com" << "site.com";
        QTest::newRow("port") << "https://site.com:8443/x" << "site.com:8443" << "site.com";
        QTest::newRow("ip") << "http://192.168.0.1:8080/admin/" << "192.168.0.1:8080/admin" << "192.168.0.1:8080";
        QTest::newRow("local") << "http://router/" << "router" << "router";
        QTest::newRow("ssh") << "ssh://site.com" << "ssh://site.com" << "ssh://site.com";
        QTest::newRow("android") << "android://aBc_-==@com.site.app/" << "android:com.site.app" << "site.com";
        QTest::newRow("android ar") << "androidapp://ar.com.banco.movil" << "android:ar.com.banco.movil"
                                    << "banco.com.ar";
        QTest::newRow("command") << "cmd://ssh a" << "cmd://ssh a" << "cmd://ssh a";
        QTest::newRow("empty") << " " << "" << "";
    }

    void testSites()
    {
        QFETCH(QString, url);
        const auto site = LoginSite::fromUrl(url);
        QTEST(site.key, "key");
        QTEST(site.domain, "domain");
    }

    void testIdentical()
    {
        // As Firefox, Chrome and a person would save it
        auto* own = add("https://www.site.com/login", "fede@mail.com", "one", "My account");
        own->setNotes("From 2015");
        add("https://site.com", "Fede@mail.com ", "one", "https://site.com");
        add("http://site.com/", "fede@mail.com", "one", "site.com (fede@mail.com)");
        add("https://other.com");
        add("https://site.com", "someone@mail.com");

        const auto groups = find();
        QCOMPARE(groups.size(), 1);
        QCOMPARE(groups.first().kind, DuplicateGroup::Identical);
        QCOMPARE(groups.first().entries.size(), 3);
        QCOMPARE(groups.first().entries.first(), own);

        DuplicateFinder::merge(own, groups.first().entries.mid(1));
        QVERIFY(find().isEmpty());
        QCOMPARE(m_db->metadata()->recycleBin()->entries().size(), 2);
        QCOMPARE(own->url(), QString("https://www.site.com/login"));
        QCOMPARE(own->notes(), QString("From 2015"));
        QVERIFY(own->attributes()->customKeys().isEmpty());
    }

    // Things that look alike but aren't the same login
    void testNotDuplicates()
    {
        add("https://one.github.io");
        add("https://two.github.io");
        add("http://192.168.0.1:8080");
        add("http://192.168.0.1:9090");
        add("https://bank.com.ar");
        add("https://shop.com.ar");
        add("", "fede", "one", "Alarm");
        add("", "fede", "one", "Safe");
        add("https://empty.com", "a", "");
        add("https://empty.com", "a", "");
        auto* old = add("https://site.com");
        add("https://site.com");
        m_db->recycleEntry(old);
        QCOMPARE(find().size(), 0);
    }

    void testSharedFoldersAreLeftOut()
    {
        auto* folder = new Group();
        folder->setUuid(QUuid::createUuid());
        folder->setParent(m_db->rootGroup());
        add("https://site.com")->setGroup(folder);
        add("https://site.com");
        QCOMPARE(find().size(), 1);
        KeeShareSettings::Reference reference;
        reference.type = KeeShareSettings::SynchronizeWith;
        reference.path = "shared.kdbx";
        KeeShare::setReferenceTo(folder, reference);
        QCOMPARE(find().size(), 0);
    }

    void testMergeKeepsEverything()
    {
        auto* first = add("https://site.com", "fede", "one", "Site at work");
        first->setNotes("First");
        first->attachments()->set("key.txt", "1");
        first->attributes()->set("PIN", "11", true);
        first->setTags("work");
        first->setTotp(Totp::createSettings("JBSWY3DPEHPK3PXP"));
        auto* second = add("https://mail.site.com", "fede", "one", "Mail");
        second->setNotes("Second");
        second->attachments()->set("key.txt", "2");
        second->attachments()->set("same.txt", "1");
        second->attributes()->set("PIN", "22", true);
        second->attributes()->set("KP2A_URL", "https://site.net");
        second->setTags("home");
        second->autoTypeAssociations()->add({"Mail*", ""});
        const auto created = Clock::currentDateTimeUtc().addYears(-5);
        auto times = second->timeInfo();
        times.setCreationTime(created);
        second->setTimeInfo(times);
        auto* app = add("android://x==@com.site.app/", "", "one");

        const auto groups = find();
        QCOMPARE(groups.size(), 1);
        const auto group = groups.first();
        QCOMPARE(group.kind, DuplicateGroup::Mergeable);
        QCOMPARE(group.entries.size(), 3);
        QCOMPARE(group.entries.first(), first);
        QCOMPARE(group.differences,
                 DuplicateGroup::Sites | DuplicateGroup::Apps | DuplicateGroup::Titles | DuplicateGroup::Notes
                     | DuplicateGroup::Attachments | DuplicateGroup::Attributes | DuplicateGroup::Users);

        const auto planned = DuplicateFinder::merge(first, {second, app}, true);
        QCOMPARE(first->notes(), QString("First"));
        QVERIFY(!second->isRecycled());

        const auto history = first->historyItems().size();
        const auto added = DuplicateFinder::merge(first, {second, app});
        QCOMPARE(added.urls, planned.urls);
        QCOMPARE(added.attributes, planned.attributes);
        QCOMPARE(added.attachments, planned.attachments);

        QCOMPARE(first->getAllUrls(),
                 QStringList({"https://site.com",
                              "https://mail.site.com",
                              "https://site.net",
                              "android://x==@com.site.app/"}));
        QCOMPARE(first->notes(), QString("First\n\nSecond\n\nAlso saved as: Mail"));
        QCOMPARE(first->attachments()->value("key.txt"), QByteArray("1"));
        QCOMPARE(first->attachments()->value("key (2).txt"), QByteArray("2"));
        QCOMPARE(first->attachments()->keys().size(), 2);
        QCOMPARE(first->attributes()->value("PIN"), QString("11"));
        QCOMPARE(first->attributes()->value("PIN (2)"), QString("22"));
        QVERIFY(first->attributes()->isProtected("PIN (2)"));
        QCOMPARE(first->tagList().size(), 2);
        QCOMPARE(first->autoTypeAssociations()->size(), 1);
        QVERIFY(first->hasTotp());
        QCOMPARE(first->timeInfo().creationTime(), created);
        QCOMPARE(first->historyItems().size(), history + 1);
        QCOMPARE(first->historyItems().last()->notes(), QString("First"));
        QVERIFY(second->isRecycled() && app->isRecycled());
    }

    void testMovesTotpAndPasskey()
    {
        auto* keep = add("https://site.com");
        auto* other = add("https://site.com");
        other->setTotp(Totp::createSettings("JBSWY3DPEHPK3PXP"));
        other->attributes()->set(EntryAttributes::KPEX_PASSKEY_CREDENTIAL_ID, "id", true);
        other->attributes()->set(EntryAttributes::KPEX_PASSKEY_PRIVATE_KEY_PEM, "pem", true);
        QCOMPARE(find().first().kind, DuplicateGroup::Identical);
        QCOMPARE(find().first().entries.first(), other);
        DuplicateFinder::merge(keep, {other});
        QCOMPARE(keep->totp(), other->totp());
        QVERIFY(keep->hasPasskey());
        QCOMPARE(keep->attributes()->value(EntryAttributes::KPEX_PASSKEY_PRIVATE_KEY_PEM), QString("pem"));
        QVERIFY(keep->attributes()->isProtected(EntryAttributes::KPEX_PASSKEY_PRIVATE_KEY_PEM));
    }

    void testConflicts()
    {
        auto* older = add("https://site.com", "fede", "old");
        add("https://site.com", "fede", "old");
        auto* newer = add("https://site.com", "FEDE", "new");
        auto times = newer->timeInfo();
        times.setLastModificationTime(Clock::currentDateTimeUtc().addDays(1));
        newer->setTimeInfo(times);

        auto groups = find();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups[0].kind, DuplicateGroup::Identical);
        QCOMPARE(groups[1].kind, DuplicateGroup::Conflict);
        QCOMPARE(groups[1].entries, QList<Entry*>({newer, older}));
        QVERIFY(groups[1].differences & DuplicateGroup::Passwords);

        DuplicateFinder::merge(newer, {older});
        QCOMPARE(newer->password(), QString("new"));

        // Two passkeys or two TOTP are never merged as if they were the same
        init();
        add("https://site.com")->attributes()->set(EntryAttributes::KPEX_PASSKEY_CREDENTIAL_ID, "1");
        add("https://site.com")->attributes()->set(EntryAttributes::KPEX_PASSKEY_CREDENTIAL_ID, "2");
        add("https://site.org")->setTotp(Totp::createSettings("JBSWY3DPEHPK3PXP"));
        add("https://site.org")->setTotp(Totp::createSettings("JBSWY3DPEHPK3PXQ"));
        groups = find();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups[0].kind, DuplicateGroup::Conflict);
        QCOMPARE(groups[1].kind, DuplicateGroup::Conflict);

        // Another subdomain with another password may well be another account
        init();
        add("https://a.site.com", "fede", "1");
        add("https://b.site.com", "fede", "2");
        QVERIFY(find().isEmpty());
    }

    // Whatever is in the database, merging leaves each piece of data in some entry
    void testNothingIsEverLost()
    {
        QRandomGenerator random(20261224);
        const auto one = [&](const QStringList& options) { return options.at(random.bounded(int(options.size()))); };
        for (int round = 0; round < 400; ++round) {
            init();
            for (int i = random.bounded(3, 14); i > 0; --i) {
                auto* entry = add(one({"https://site.com", "https://www.site.com/login", "http://site.com", "",
                                       "https://mail.site.com", "android://x@com.site.app/", "https://other.com",
                                       "\"https://site.com/x\"", "https://*.site.com", "192.168.0.1:8080"}),
                                  one({"fede@mail.com", "Fede@mail.com ", "ana", ""}),
                                  one({"one", "one", "two", ""}),
                                  one({"Site", "site.com", "", "Work"}));
                entry->setNotes(one({"", "", "note", "other note", "a note", " "}));
                if (random.bounded(4) == 0) {
                    entry->attachments()->set(one({"a.txt", "b"}), one({"1", "2"}).toUtf8());
                }
                if (random.bounded(4) == 0) {
                    entry->attributes()->set(one({"PIN", "Phone"}), one({"11", "22"}), true);
                }
                if (random.bounded(6) == 0) {
                    entry->setTotp(Totp::createSettings(one({"JBSWY3DPEHPK3PXP", "JBSWY3DPEHPK3PXQ"})));
                }
                if (random.bounded(8) == 0) {
                    entry->attributes()->set(EntryAttributes::KPEX_PASSKEY_CREDENTIAL_ID, one({"1", "2"}), true);
                }
                if (random.bounded(6) == 0) {
                    entry->setTags(one({"x", "y"}));
                }
            }

            // Everything that is in entries that aren't in the recycle bin
            const auto contents = [this] {
                QSet<QString> all;
                for (const auto* entry : m_db->rootGroup()->entriesRecursive()) {
                    if (entry->isRecycled()) {
                        continue;
                    }
                    const auto user = LoginSite::normalizedUser(entry->username());
                    for (const auto& site : LoginSite::ofEntry(entry)) {
                        all << "login|" + site.key + '|' + user + '|' + entry->password();
                    }
                    all << "password|" + entry->password();
                    for (const auto& name : entry->attachments()->keys()) {
                        all << "file|" + QString::fromUtf8(entry->attachments()->value(name));
                    }
                    for (const auto& name : {"PIN", "Phone", "PIN (2)", "Phone (2)"}) {
                        if (entry->attributes()->hasKey(name)) {
                            all << QString("attribute|%1|%2").arg(QString(name).section(' ', 0, 0),
                                                                  entry->attributes()->value(name));
                        }
                    }
                    if (entry->hasTotp()) {
                        all << "totp|" + QString(entry->totpSettings()->key);
                    }
                    all << "passkey|" + entry->attributes()->value(EntryAttributes::KPEX_PASSKEY_CREDENTIAL_ID);
                    for (const auto& tag : entry->tagList()) {
                        all << "tag|" + tag;
                    }
                    for (const auto& note : {"other note", "a note"}) {
                        if (entry->notes().contains(note)) {
                            all << QString("note|") + note;
                        }
                    }
                }
                // The same login without its user is no news if it is there with it
                return all;
            };

            const auto before = contents();
            const auto count = m_db->rootGroup()->entriesRecursive().size();
            for (int step = 0; step < 50; ++step) {
                DuplicateGroup next;
                for (const auto& group : find()) {
                    if (group.kind != DuplicateGroup::Conflict) {
                        next = group;
                        break;
                    }
                }
                if (next.entries.isEmpty()) {
                    break;
                }
                QVERIFY(step < 49);
                // Also if the one to keep is another than the suggested
                auto others = next.entries;
                auto* keep = others.takeAt(random.bounded(int(others.size())));
                DuplicateFinder::merge(keep, others);
            }
            const auto after = contents();
            for (const auto& item : before) {
                if (after.contains(item)) {
                    continue;
                }
                // Those without a user now have it
                const auto parts = item.split('|');
                const bool nowWithUser =
                    parts.first() == "login" && parts.at(2).isEmpty()
                    && std::any_of(after.cbegin(), after.cend(), [&](const QString& other) {
                           return other.startsWith("login|" + parts.at(1) + '|') && other.endsWith('|' + parts.at(3));
                       });
                QVERIFY2(nowWithUser, qPrintable(QString("Round %1 lost %2").arg(round).arg(item)));
            }
            QCOMPARE(m_db->rootGroup()->entriesRecursive().size(), count);
        }
    }

    void testReferences()
    {
        auto* keep = add("https://site.com", "fede", "one", "Site");
        auto* copy = add("https://site.com", "fede", "one", "Site");
        auto* rival = add("https://site.com", "fede", "two", "Site");
        auto* user = add("https://user.com", "x", QString("{REF:P@I:%1}").arg(copy->uuidToHex()));
        auto* user2 = add("https://user2.com", "x", QString("{REF:P@I:%1}").arg(rival->uuidToHex()));

        DuplicateFinder::merge(keep, {copy});
        QVERIFY(user->hasReferencesTo(keep->uuid()));
        QCOMPARE(user->resolveMultiplePlaceholders(user->password()), QString("one"));

        // With another password, whoever used it must not get this one
        DuplicateFinder::merge(keep, {rival});
        QCOMPARE(user2->password(), QString("two"));
        QCOMPARE(keep->password(), QString("one"));
    }

    void testReferenceIsNotKept()
    {
        auto* real = add("https://site.com");
        auto* clone = add("https://site.com", "fede@mail.com", QString("{REF:P@I:%1}").arg(real->uuidToHex()));
        clone->setNotes("Notes");
        const auto groups = find();
        QCOMPARE(groups.size(), 1);
        QCOMPARE(groups.first().entries.first(), real);
        // Even if it is chosen by hand
        DuplicateFinder::merge(clone, {real});
        QCOMPARE(clone->password(), QString("one"));
    }

    void testNeedsRecycleBin()
    {
        auto* keep = add("https://site.com");
        auto* copy = add("https://site.com");
        m_db->metadata()->setRecycleBinEnabled(false);
        DuplicateFinder::merge(keep, {copy});
        QCOMPARE(m_db->rootGroup()->entries().size(), 2);
    }

    void testIgnore()
    {
        add("https://site.com");
        add("https://site.com");
        DuplicateFinder::ignore(find().first().entries);
        QVERIFY(find().isEmpty());
        add("https://site.com");
        QCOMPARE(find().size(), 1);
    }

    void testUserUnknown()
    {
        add("https://site.com", "");
        add("https://site.com", "a");
        QCOMPARE(find().size(), 1);
        // It could be either
        add("https://site.com", "b");
        QCOMPARE(find().size(), 0);
    }

    void testReport()
    {
        add("https://site.com");
        add("https://site.com");
        add("https://other.com", "fede", "1");
        add("https://other.com", "fede", "2");
        DuplicatesWidget widget;
        widget.setDatabase(m_db);
        widget.show();
        auto* tree = widget.findChild<QTreeWidget*>();
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        QCOMPARE(tree->topLevelItem(0)->childCount(), 1);
        auto* conflict = tree->topLevelItem(1)->child(0);
        auto* merge = widget.findChild<QPushButton*>("mergeButton");
        QVERIFY(!merge->isEnabled());
        tree->setCurrentItem(conflict);
        QVERIFY(!merge->isEnabled());
        tree->setCurrentItem(conflict->child(1));
        QVERIFY(merge->isEnabled());
        merge->click();
        QCOMPARE(tree->topLevelItemCount(), 1);
        QCOMPARE(m_db->metadata()->recycleBin()->entries().size(), 1);
        widget.hide();
        QCOMPARE(tree->topLevelItemCount(), 0);
    }

    void testManyEntries()
    {
        m_db->setEmitModified(false);
        for (int i = 0; i < 6000; ++i) {
            add(QString("https://www.site%1.com/login").arg(i / 3), "fede", "one");
        }
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(find().size(), 2000);
        qInfo("6000 entries: %lld ms", timer.elapsed());
        QVERIFY(timer.elapsed() < 20000);
    }
};

QTEST_MAIN(TestDuplicates)
#include "TestDuplicates.moc"
