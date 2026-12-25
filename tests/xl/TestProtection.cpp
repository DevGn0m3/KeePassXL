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

#include "core/Config.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/PasswordHealth.h"
#include "crypto/Crypto.h"
#include "crypto/kdf/AesKdf.h"
#include "crypto/kdf/Argon2Kdf.h"
#include "format/KeePass2.h"
#include "gui/Application.h"
#include "gui/CategoryListWidget.h"
#include "gui/DatabaseWidget.h"
#include "gui/MessageBox.h"
#include "gui/PasswordWidget.h"
#include "gui/databasekey/PasswordEditWidget.h"
#include "keeshare/KeeShare.h"
#include "keys/CompositeKey.h"
#include "keys/PasswordKey.h"
#include "core/Metadata.h"
#include "xl/EmergencyKit.h"
#include "xl/MasterPassword.h"
#include "xl/ProtectionPage.h"
#include "xl/TemplateGenerator.h"

#include <QDir>
#include <QElapsedTimer>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

class TestProtection : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_config;

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        Config::createConfigFromFile(m_config.filePath("config.ini"), m_config.filePath("local.ini"));
        KeeShare::init(this);
    }

    void testInvented_data()
    {
        QTest::addColumn<QString>("password");
        QTest::addColumn<double>("most");
        QTest::addColumn<QString>("pattern");

        QTest::newRow("name and year") << "Federico1985" << 20.0 << "1985";
        QTest::newRow("club") << "BocaJuniors2024!" << 28.0 << "BocaJuniors";
        QTest::newRow("letters changed") << "C0ntr4s3ña" << 20.0 << "C0ntr4s3";
        QTest::newRow("keyboard") << "qwertyuiop123456" << 20.0 << "qwertyuiop";
        QTest::newRow("date") << "Martina23051987" << 30.0 << "23051987";
        QTest::newRow("repeated") << "aaaaaaaaaaaaaaaaaaaaaaaa" << 20.0 << "aaaa";
        QTest::newRow("spanish, long") << "MiPerroSeLlamaToby2019" << 74.0 << "Toby";
    }

    void testInvented()
    {
        QFETCH(QString, password);
        QFETCH(double, most);
        QFETCH(QString, pattern);
        const MasterPassword result(password);
        qInfo() << password << result.bits() << "zxcvbn" << PasswordHealth(password).entropy() << result.patterns();
        QVERIFY(result.bits() > 0);
        QVERIFY(result.bits() <= most);
        QVERIFY(result.patterns().join('\n').contains(pattern));
        QVERIFY(!result.isStrong());
    }

    // What the program generates is never called weak
    void testRandom()
    {
        QVERIFY(MasterPassword("").bits() == 0);
        for (const auto* language : {"es_AR", "en_US", "pt_BR", "ja_JP"}) {
            const auto password = MasterPassword::generate(language);
            const MasterPassword result(password);
            qInfo() << language << password << result.bits() << result.patterns();
            QVERIFY(result.isStrong());
            QVERIFY(password.count('-') >= 5);
        }
        TemplateGenerator random;
        QVERIFY(random.setTemplate("[Pattern:aaaaaaaaaaaaaaaaaaaaaaaa]"));
        for (int i = 0; i < 20; ++i) {
            const auto password = random.generate();
            QVERIFY2(MasterPassword(password).isStrong(), qPrintable(password));
        }
        // Long ones don't take forever
        QElapsedTimer timer;
        timer.start();
        MasterPassword(QString("a1b2").repeated(500));
        qInfo() << "long password:" << timer.elapsed() << "ms";
        QVERIFY(timer.elapsed() < 5000);
    }

    void testYears()
    {
        QVERIFY(qAbs(MasterPassword::yearsToGuess(1, 1000, 1) * 365.25 * 24 * 3600 - 1) < 0.001);
        QVERIFY(MasterPassword::yearsToGuess(77, 1000, 10000) > 1e9);
    }

    void testKdf()
    {
        const auto kdf = StrongKdf::create(StrongKdf::Phones);
        qInfo() << kdf->toString() << StrongKdf::measure(*kdf) << "ms";
        QCOMPARE(kdf->uuid(), KeePass2::KDF_ARGON2ID);
        QCOMPARE(StrongKdf::memory(*kdf), 64);
        QVERIFY(kdf->rounds() >= StrongKdf::MinimumRounds);
        QVERIFY(kdf->seed() != QByteArray(32, 0));

        const auto everyday = StrongKdf::create();
        qInfo() << everyday->toString() << StrongKdf::measure(*everyday) << "ms";
        QVERIFY(StrongKdf::memory(*everyday) >= 64 && StrongKdf::memory(*everyday) <= 256);

        AesKdf aes;
        QVERIFY(StrongKdf::isWeaker(aes, *kdf));
        QVERIFY(!StrongKdf::isWeaker(*kdf, aes));
        QVERIFY(!StrongKdf::isWeaker(*kdf, *kdf));
        // More memory never becomes less
        Argon2Kdf huge(Argon2Kdf::Type::Argon2d);
        huge.setMemory(Argon2Kdf::toKibibytes(2048));
        huge.setRounds(1);
        QVERIFY(!StrongKdf::isWeaker(huge, *kdf));
    }

    // When choosing the master password
    void testAdvice()
    {
        PasswordEditWidget widget;
        widget.changeVisiblePage(KeyComponentWidget::Page::Edit);
        auto* edit = widget.findChild<PasswordWidget*>("enterPasswordEdit");
        auto* repeat = widget.findChild<PasswordWidget*>("repeatPasswordEdit");
        QVERIFY(edit && repeat);
        const auto answer = [](QMessageBox::ButtonRole role) {
            QTimer::singleShot(0, qApp, [role] {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                QVERIFY(box);
                for (auto* button : box->buttons()) {
                    if (box->buttonRole(button) == role) {
                        button->click();
                        return;
                    }
                }
                QFAIL("no such button");
            });
        };
        const QString invented("MiPerroSeLlamaToby2019");
        edit->setText(invented);
        repeat->setText(invented);
        answer(QMessageBox::DestructiveRole);
        QVERIFY(ProtectionWidget::acceptMasterPassword(&widget));
        answer(QMessageBox::RejectRole);
        QVERIFY(!ProtectionWidget::acceptMasterPassword(&widget));
        QCOMPARE(edit->text(), invented);

        MessageBox::setNextAnswer(MessageBox::Ok);
        answer(QMessageBox::AcceptRole);
        QVERIFY(!ProtectionWidget::acceptMasterPassword(&widget));
        QVERIFY(edit->text() != invented);
        QCOMPARE(edit->text(), repeat->text());
        // The new one is accepted without asking anything
        QVERIFY(ProtectionWidget::acceptMasterPassword(&widget));
    }

    // Everything to open it, and no secret
    void testEmergencyKit()
    {
        QTemporaryDir dir;
        Database db;
        db.metadata()->setName("Family & <friends>");
        auto key = QSharedPointer<CompositeKey>::create();
        key->addKey(QSharedPointer<PasswordKey>::create("very secret"));
        QVERIFY(db.setKey(key));
        db.setKdf(StrongKdf::create());
        QVERIFY(db.saveAs(dir.filePath("kit.kdbx")));
        const auto html = EmergencyKit::html(db);
        QVERIFY(html.contains("Family &amp; &lt;friends&gt;"));
        QVERIFY(html.contains("kit.kdbx"));
        QVERIFY(!html.contains("very secret"));
        QVERIFY(!html.contains("Key file", Qt::CaseInsensitive) || html.contains("or the key file"));

        const auto path = qEnvironmentVariable("KIT", dir.filePath("kit.pdf"));
        QVERIFY(EmergencyKit::savePdf(db, path));
        QFile pdf(path);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QVERIFY(pdf.read(5) == "%PDF-");
        QVERIFY(!EmergencyKit::savePdf(db, dir.filePath("missing/kit.pdf")));
    }

    void testStrengthen()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("test.kdbx");
        auto db = QSharedPointer<Database>::create();
        auto weak = QSharedPointer<AesKdf>::create();
        weak->setRounds(1000);
        weak->randomizeSeed();
        db->setKdf(weak);
        auto key = QSharedPointer<CompositeKey>::create();
        key->addKey(QSharedPointer<PasswordKey>::create("Federico1985"));
        QVERIFY(db->setKey(key));
        db->rootGroup()->setName("kept");
        QVERIFY(db->saveAs(path));

        DatabaseWidget widget(db);
        widget.show();
        widget.switchToDatabaseReports();
        auto* page = widget.findChild<ProtectionWidget*>();
        QVERIFY(page);
        const auto rating = [page](const char* name) {
            return page->findChild<QLabel*>(name)->property("rating").toInt();
        };
        auto* pages = qobject_cast<QStackedWidget*>(page->parentWidget());
        QVERIFY(pages);
        widget.findChild<ReportsDialog*>()->findChild<CategoryListWidget*>()->setCurrentCategory(pages->indexOf(page));
        QVERIFY(page->isVisible());
        QTRY_COMPARE(rating("costText"), int(ProtectionWidget::Bad));
        QCOMPARE(rating("cipherText"), int(ProtectionWidget::Good));
        QCOMPARE(rating("secondText"), int(ProtectionWidget::Unknown));

        auto* edit = page->findChild<PasswordWidget*>("masterPasswordEdit");
        auto* check = page->findChild<QPushButton*>("checkButton");
        edit->setText("another");
        check->click();
        QCOMPARE(rating("passwordText"), int(ProtectionWidget::Unknown));
        edit->setText("Federico1985");
        check->click();
        QCOMPARE(rating("passwordText"), int(ProtectionWidget::Bad));
        QVERIFY(page->findChild<QLabel*>("passwordText")->text().contains("1985"));

        const auto files = [&dir] { return QDir(dir.path()).entryList({"*.before-strengthen-*.kdbx"}); };
        MessageBox::setNextAnswer(MessageBox::Yes);
        page->findChild<QPushButton*>("strengthenButton")->click();
        qInfo() << page->findChild<QLabel*>("resultText")->text() << db->kdf()->toString();
        QCOMPARE(files().size(), 1);
        QCOMPARE(db->kdf()->uuid(), KeePass2::KDF_ARGON2ID);
        QVERIFY(!db->isModified());

        // Both files open with the same password, and only the new one changed
        const auto opened = QSharedPointer<Database>::create();
        QVERIFY(opened->open(path, key));
        QCOMPARE(opened->rootGroup()->name(), QString("kept"));
        QCOMPARE(opened->kdf()->uuid(), KeePass2::KDF_ARGON2ID);
        QVERIFY(StrongKdf::memory(*opened->kdf()) >= 64);
        QVERIFY(opened->open(dir.filePath(files().first()), key));
        QCOMPARE(StrongKdf::memory(*opened->kdf()), 0);

        // The second time there is nothing to do, and no more copies
        MessageBox::setNextAnswer(MessageBox::Yes);
        page->findChild<QPushButton*>("strengthenButton")->click();
        QCOMPARE(files().size(), 1);
        qInfo() << page->findChild<QLabel*>("resultText")->text();

        if (qEnvironmentVariableIsSet("SHOT")) {
            widget.resize(1000, 700);
            QTest::qWait(2500);
            edit->setText("Federico1985");
            check->click();
            QTest::qWait(200);
            widget.grab().save(qEnvironmentVariable("SHOT"));
        }
    }
};

int main(int argc, char* argv[])
{
    Application app(argc, argv);
    app.applyTheme();
    TestProtection test;
    return QTest::qExec(&test, argc, argv);
}
#include "TestProtection.moc"
