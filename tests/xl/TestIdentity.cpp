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

#include "config-keepassx-tests.h"

#include "browser/BrowserSettings.h"
#include "browser/NativeMessageInstaller.h"
#include "core/Config.h"
#include "core/Entry.h"
#include "core/Translator.h"
#include "crypto/Crypto.h"
#include "gui/AboutDialog.h"
#include "gui/Application.h"
#include "gui/MainWindow.h"
#include "xl/BrandTranslator.h"
#include "xl/HybridChannel.h"
#include "xl/ImportSettings.h"
#include "xl/MaskedAttributes.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QXmlStreamReader>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestIdentity : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    static void write(const QString& path, const QByteArray& data)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }

    static QJsonObject readJson(const QString& path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        Config::createConfigFromFile(m_dir.filePath("keepassxl.ini"), {});
    }

    void testRebrand_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("expected");
        QTest::newRow("name") << "Welcome to KeePassXC 2" << "Welcome to KeePassXL 2";
        QTest::newRow("end") << "Quit KeePassXC." << "Quit KeePassXL.";
        QTest::newRow("twice") << "KeePassXC (KeePassXC)" << "KeePassXL (KeePassXL)";
        QTest::newRow("extension") << "Install KeePassXC-Browser" << "Install KeePassXC-Browser";
        QTest::newRow("team") << "KeePassXC Team" << "KeePassXC Team";
        QTest::newRow("link") << "https://x/KeePassXC/issues" << "https://x/KeePassXC/issues";
        QTest::newRow("other") << "KeePass 1 database" << "KeePass 1 database";
    }

    void testRebrand()
    {
        QFETCH(QString, text);
        QFETCH(QString, expected);
        QCOMPARE(BrandTranslator::rebrand(text), expected);
    }

    void testTranslatedTexts()
    {
        for (const auto* language : {"en", "es", "de"}) {
            Translator::installTranslators(language);
            const auto text = QCoreApplication::translate("AboutDialog", "About KeePassXC");
            QVERIFY2(text.contains("KeePassXL"), qPrintable(text));
            QVERIFY2(!text.contains("KeePassXC"), qPrintable(text));
        }
        QCOMPARE(QCoreApplication::translate("Nothing", "Not translated"), QString("Not translated"));
    }

    // KeePassXL's own texts have their translation, and those that name KeePassXC mean it
    void testOwnTexts()
    {
        Translator::installTranslators("es");
        QFile file(QStringLiteral(KEEPASSX_TEST_DATA_DIR "/../../share/xl/keepassxl_es.ts"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QXmlStreamReader xml(&file);
        QString context;
        QString source;
        int count = 0;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement) {
                continue;
            }
            if (xml.name() == QLatin1String("name")) {
                context = xml.readElementText();
            } else if (xml.name() == QLatin1String("source")) {
                source = xml.readElementText();
            } else if (xml.name() == QLatin1String("translation")) {
                const auto translation = xml.readElementText();
                QCOMPARE(QCoreApplication::translate(context.toUtf8(), source.toUtf8()), translation);
                ++count;
            }
        }
        QVERIFY(!xml.hasError());
        QVERIFY(count > 200);

        Translator::installTranslators("en");
        const auto* english = "Use KeePassXL with the official extension even if KeePassXC is installed";
        QCOMPARE(BrandTranslator().translate("PeerGuard", english, nullptr, -1), QString()); // so it stays as it is
    }

    // The About dialog says which post-quantum protection this build really has
    void testAbout()
    {
        AboutDialog dialog; // in any language: the tests before leave their translations installed
        const auto* label = dialog.findChild<QLabel*>("postQuantumLabel");
        QVERIFY(label);
        QCOMPARE(label->text().contains("ML-KEM-1024"), HybridChannel::isAvailable());
        QCOMPARE(label->text().contains(QObject::tr("Browser channel: not available in this build.")),
                 !HybridChannel::isAvailable());
        const auto* name = dialog.findChild<QLabel*>("nameLabel");
        QVERIFY(name && name->text().contains("KeePassXL " KEEPASSXL_VERSION));
        const auto* website = dialog.findChild<QLabel*>("label_2");
        QVERIFY(website && website->text().contains("github.com/DevGn0m3/KeePassXL"));
    }

    void testImportSettings()
    {
        const auto from = m_dir.filePath("a/keepassxc");
        const auto to = m_dir.filePath("a/keepassxl");
        QVERIFY(!importSettingsFolder(from, to));

        write(from + "/keepassxc.ini", "[General]\nConfigVersion=2\n");
        write(from + "/wordlists/mine.txt", "one\ntwo\n");
        write(from + "/other.txt", "x");
        QVERIFY(importSettingsFolder(from, to));
        QVERIFY(QFile::exists(to + "/keepassxl.ini"));
        QVERIFY(QFile::exists(to + "/wordlists/mine.txt"));
        QVERIFY(!QFile::exists(to + "/other.txt"));
        QVERIFY(QFile::exists(from + "/keepassxc.ini"));

        // Only the first time
        write(to + "/keepassxl.ini", "[Mine]\n");
        QVERIFY(!importSettingsFolder(from, to));
        QFile kept(to + "/keepassxl.ini");
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), QByteArray("[Mine]\n"));
    }

    // KeePassXC keeps answering its extension if it was there first
    void testBrowserRegistration()
    {
#if !defined(Q_OS_LINUX)
        QSKIP("Uses the Linux locations");
#endif
        qputenv("HOME", QFile::encodeName(m_dir.path()));
        qputenv("APPIMAGE", "/opt/keepassxl-proxy.AppImage"); // only read by the AppImage's build
        const auto folder = m_dir.filePath(".mozilla/native-messaging-hosts/");
        const auto official = folder + "org.keepassxc.keepassxc_browser.json";
        const auto own = folder + "org.keepassxl.keepassxl_browser.json";
        const auto firefox = BrowserShared::SupportedBrowsers::FIREFOX;
        NativeMessageInstaller installer;

        QVERIFY(!installer.isBrowserEnabled(firefox));
        installer.setBrowserEnabled(firefox, true);
        QVERIFY(installer.isBrowserEnabled(firefox));
        QCOMPARE(readJson(own)["name"].toString(), QString("org.keepassxl.keepassxl_browser"));
        QCOMPARE(readJson(own)["allowed_extensions"].toArray().first().toString(), QString("keepassxl-browser@keepassxl"));
        QVERIFY(readJson(own)["path"].toString().contains("keepassxl-proxy"));
        QVERIFY(readJson(official)["path"].toString().contains("keepassxl-proxy"));

        installer.setBrowserEnabled(firefox, false);
        QVERIFY(!QFile::exists(own));
        QVERIFY(!QFile::exists(official));

        const auto foreignProxy = m_dir.filePath("keepassxc-proxy");
        write(foreignProxy, "x");
        const auto foreign = QJsonDocument(QJsonObject{{"path", foreignProxy}}).toJson();
        write(official, foreign);
        installer.setBrowserEnabled(firefox, true);
        QVERIFY(QFile::exists(own));
        QCOMPARE(readJson(official)["path"].toString(), foreignProxy);
        installer.setBrowserEnabled(firefox, false);
        QCOMPARE(readJson(official)["path"].toString(), foreignProxy);
    }

    void testMaskedAttributes()
    {
        MaskedAttributes a;
        a.insert(EntryAttributes::TitleKey, "title");
        a.insert(EntryAttributes::PasswordKey, QString::fromUtf8("contraseña €𝄞"));
        a.insert("extra", "");
        QCOMPARE(a.value(EntryAttributes::PasswordKey), QString::fromUtf8("contraseña €𝄞"));
        QCOMPARE(a.value("extra"), QString(""));
        QVERIFY(a.value("missing").isNull());
        QCOMPARE(a.keys().size(), 3);
        QVERIFY(a.values().contains("title"));

        auto b = a;
        QVERIFY(a == b);
        b.insert(EntryAttributes::PasswordKey, a.value(EntryAttributes::PasswordKey)); // other mask, same text
        QVERIFY(a == b);
        b.insert(EntryAttributes::PasswordKey, "different");
        QVERIFY(a != b);
        QCOMPARE(b.remove("extra"), 1);
        QVERIFY(!b.contains("extra"));
        QVERIFY(a != b);

        QStringList seen;
        for (auto it = a.constBegin(); it != a.constEnd(); ++it) {
            seen << it.key() + "=" + it.value();
        }
        QCOMPARE(seen.size(), 3);
        QVERIFY(seen.contains("Title=title"));
    }
};

int main(int argc, char* argv[])
{
    Application app(argc, argv);
    app.applyTheme();
    TestIdentity test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestIdentity.moc"
