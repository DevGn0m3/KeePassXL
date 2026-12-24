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

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "core/Totp.h"
#include "crypto/Crypto.h"
#include "crypto/CryptoHash.h"
#include "crypto/Random.h"
#include "crypto/kdf/Argon2Kdf.h"
#include "format/KeePass2.h"
#include "keys/CompositeKey.h"
#include "keys/PasswordKey.h"
#include "xl/MaskedAttachments.h"
#include "xl/ScrubbingFree.h"
#include "xl/SecretBytes.h"

#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <cstring>

#ifdef Q_OS_WIN
#undef NOMINMAX
#define NOMINMAX
#include <windows.h>
#endif

/**
 * Looks for secrets in this process's own memory, the way a memory dump would.
 * The test only keeps its needles XORed so that it doesn't find itself.
 */
class TestMemory : public QObject
{
    Q_OBJECT

private:
    static constexpr char Veil = 0x5a;

    struct Needle
    {
        QByteArray veiled;

        static Needle fromBytes(QByteArray bytes)
        {
            for (auto& c : bytes) {
                c ^= Veil;
            }
            return {bytes};
        }

        static Needle fromUtf16(const QString& text)
        {
            return fromBytes(QByteArray(reinterpret_cast<const char*>(text.constData()), text.size() * 2));
        }
    };

    static QString unveil(const Needle& needle)
    {
        SecretBytes bytes(QByteArray(needle.veiled.constData(), needle.veiled.size()));
        for (auto& c : bytes) {
            c ^= Veil;
        }
        return QString::fromUtf8(bytes);
    }

    static Needle randomSecret()
    {
        return Needle::fromBytes(randomGen()->randomArray(16).toHex());
    }

    // As TOTP keys are written
    static Needle randomBase32()
    {
        static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        auto bytes = randomGen()->randomArray(32);
        for (auto& c : bytes) {
            c = letters[static_cast<uchar>(c) % 32];
        }
        return Needle::fromBytes(bytes);
    }

    static int countIn(const char* data, qint64 size, const QByteArray& veiled)
    {
        int found = 0;
        const char first = veiled[0] ^ Veil;
        const char* end = data + size - veiled.size();
        for (const char* p = data; p <= end; ++p) {
            p = static_cast<const char*>(memchr(p, first, end - p + 1));
            if (!p) {
                break;
            }
            int i = 1;
            while (i < veiled.size() && static_cast<char>(p[i] ^ Veil) == veiled[i]) {
                ++i;
            }
            found += i == veiled.size();
        }
        return found;
    }

    // Number of copies in all writable memory of the process. Searches the second half
    // only: the allocator overwrites the start of freed blocks and leaves the rest.
    static int copies(const Needle& needle)
    {
        int found = 0;
        const auto tail = needle.veiled.mid(needle.veiled.size() / 2);
#ifdef Q_OS_WIN
        MEMORY_BASIC_INFORMATION region;
        const char* address = nullptr;
        while (VirtualQuery(address, &region, sizeof(region)) == sizeof(region)) {
            const auto* base = static_cast<const char*>(region.BaseAddress);
            if (region.State == MEM_COMMIT && (region.Protect == PAGE_READWRITE || region.Protect == PAGE_WRITECOPY)) {
                found += countIn(base, static_cast<qint64>(region.RegionSize), tail);
            }
            address = base + region.RegionSize;
        }
        return found;
#else
        QFile maps("/proc/self/maps");
        if (!maps.open(QIODevice::ReadOnly)) {
            return -1;
        }
        const auto lines = maps.readAll().split('\n');
        for (const auto& line : lines) {
            const auto fields = line.simplified().split(' ');
            if (fields.size() < 2 || !fields[1].startsWith("rw")) {
                continue;
            }
            const auto range = fields[0].split('-');
            const auto start = range[0].toULongLong(nullptr, 16);
            const auto end = range[1].toULongLong(nullptr, 16);
            found += countIn(reinterpret_cast<const char*>(start), static_cast<qint64>(end - start), tail);
        }
        return found;
#endif
    }

    static QSharedPointer<CompositeKey> makeKey(const Needle& password)
    {
        auto key = QSharedPointer<CompositeKey>::create();
        key->addKey(QSharedPointer<PasswordKey>::create(unveil(password)));
        return key;
    }

    static void
    createDatabase(const QString& path,
                   const Needle& master,
                   const Needle& title,
                   const Needle& entryPassword,
                   const Needle& totp,
                   const Needle& attachment)
    {
        Database db;
        auto kdf = QSharedPointer<Argon2Kdf>::create(Argon2Kdf::Type::Argon2id);
        kdf->setMemory(1024);
        kdf->setRounds(1);
        kdf->setParallelism(1);
        kdf->randomizeSeed();
        db.setKdf(kdf);
        QVERIFY(db.setKey(makeKey(master)));
        auto* entry = new Entry();
        entry->setUuid(QUuid::createUuid());
        entry->setTitle(unveil(title));
        entry->attributes()->set("extra", unveil(entryPassword));
        entry->setPassword(unveil(entryPassword));
        entry->setTotp(Totp::createSettings(unveil(totp)));
        entry->attachments()->set("file.txt", unveil(attachment).toUtf8());
        entry->setGroup(db.rootGroup());
        QString error;
        QVERIFY2(db.saveAs(path, Database::Atomic, {}, &error), qPrintable(error));
    }

private slots:
    void initTestCase()
    {
#if !defined(Q_OS_LINUX) && !defined(Q_OS_WIN)
        QSKIP("Not implemented on this platform");
#endif
        QVERIFY(Crypto::init());
        QVERIFY(installScrubbingFree());
    }

    void testScannerFindsCopies()
    {
        const auto secret = randomSecret();
        QCOMPARE(copies(secret), 0);
        const auto text = unveil(secret).toUtf8();
        QVERIFY(copies(secret) >= 1);
    }

    // The history of an entry repeats its files, which would use up the memory
    void testEqualAttachmentsAreShared()
    {
        const auto data = randomGen()->randomArray(1000);
        MaskedAttachments a, b;
        a.insert("one", data);
        b.insert("one", QByteArray(data.constData(), data.size()));
        QVERIFY(a == b);
        QCOMPARE(b.value("one"), data);
        QCOMPARE(a.size("one"), 1000);
        a.remove("one");
        QCOMPARE(b.value("one"), data);
        b.insert("one", "other");
        QVERIFY(a != b);
        a.insert("one", "other");
        QVERIFY(a == b);
        a.insert("empty", {});
        QVERIFY(a.contains("empty"));
        QCOMPARE(a.value("empty"), QByteArray());
        QCOMPARE(a.values().size(), 2);
        a.clear();
        QVERIFY(a.isEmpty());

        const auto size = 20 * 1024 * 1024;
        const auto large = randomGen()->randomArray(size);
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 10; ++i) {
            a.insert(QString::number(i), large);
        }
        QCOMPARE(a.value("9"), large);
        qInfo("ten times 20 MiB: %lld ms", timer.elapsed());
    }

    void testUnlockAndLock()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("test.kdbx");
        const auto master = randomSecret();
        const auto masterWide = Needle::fromUtf16(unveil(master));
        const auto masterHash =
            Needle::fromBytes(CryptoHash::hash(unveil(master).toUtf8(), CryptoHash::Sha256));
        const auto entryPassword = randomSecret();
        const auto entryPasswordWide = Needle::fromUtf16(unveil(entryPassword));
        const auto title = randomSecret();
        const auto titleWide = Needle::fromUtf16(unveil(title));
        const auto totp = randomBase32();
        const auto totpWide = Needle::fromUtf16(unveil(totp));
        const auto attachment = randomSecret();
        createDatabase(path, master, title, entryPassword, totp, attachment);

        auto db = QSharedPointer<Database>::create();
        QString error;
        QVERIFY2(db->open(path, makeKey(master), &error), qPrintable(error));
        const auto transformed = Needle::fromBytes(db->transformedDatabaseKey());

        // As the list and the preview do
        auto* opened = db->rootGroup()->entries().first();
        QVERIFY(opened->hasValidTotp());
        QCOMPARE(opened->totp().size(), 6);
        QCOMPARE(opened->attachments()->attachmentsSize(), 8 + 32);

        const QList<QPair<const char*, const Needle*>> keyMaterial = {{"master password (UTF-8)", &master},
                                                                      {"master password (UTF-16)", &masterWide},
                                                                      {"master password hash", &masterHash},
                                                                      {"database key", &transformed},
                                                                      {"entry password (UTF-8)", &entryPassword},
                                                                      {"entry password (UTF-16)", &entryPasswordWide},
                                                                      {"TOTP key (Latin-1)", &totp},
                                                                      {"TOTP key (UTF-16)", &totpWide},
                                                                      {"attachment", &attachment}};
        QStringList leaks;
        for (const auto& item : keyMaterial) {
            const int n = copies(*item.second);
            qInfo("unlocked: %s: %d", item.first, n);
            if (n) {
                leaks << QString("unlocked: %1").arg(item.first);
            }
        }
        // Titles aren't hidden, so finding this one proves that the scan sees entries
        const int visible = copies(titleWide);
        qInfo("unlocked: entry title: %d", visible);
        QVERIFY(visible >= 1);

        // And the password can still be read
        QCOMPARE(CryptoHash::hash(db->rootGroup()->entries().first()->password().toUtf8(), CryptoHash::Sha256),
                 CryptoHash::hash(unveil(entryPassword).toUtf8(), CryptoHash::Sha256));

        QCOMPARE(CryptoHash::hash(opened->attachments()->value("file.txt"), CryptoHash::Sha256),
                 CryptoHash::hash(unveil(attachment).toUtf8(), CryptoHash::Sha256));

        db.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        for (const auto& item : keyMaterial) {
            const int n = copies(*item.second);
            qInfo("locked: %s: %d", item.first, n);
            if (n) {
                leaks << QString("locked: %1").arg(item.first);
            }
        }
        QVERIFY2(leaks.isEmpty(), qPrintable(leaks.join("; ")));
    }
};

QTEST_GUILESS_MAIN(TestMemory)
#include "TestMemory.moc"
