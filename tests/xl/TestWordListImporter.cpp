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

#include "xl/WordListImporter.h"

#include "core/Config.h"
#include "crypto/Crypto.h"
#include "xl/ImportWordListDialog.h"
#include "xl/MaskedKey.h"
#include "xl/TemplateGenerator.h"

#include "gui/Application.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStringConverter>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

class TestWordListImporter : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString writeFile(const QString& name, const QByteArray& data)
    {
        const auto path = m_dir.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
            return {};
        }
        return path;
    }

    static QString manyWords()
    {
        QStringList words;
        for (char a = 'a'; a <= 'z'; ++a) {
            for (const auto* end : {"pan", "sol", "mar", "luz", "voz"}) {
                words << QChar(a) + QString(end);
            }
        }
        return words.join('\n');
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        Config::createConfigFromFile(m_dir.filePath("keepassxc.ini"), {});
    }

    void testPlainLetters_data()
    {
        QTest::addColumn<QString>("word");
        QTest::addColumn<QString>("expected");
        QTest::newRow("guarani") << QString::fromUtf8("ñembokuatia") << "nembokuatia";
        QTest::newRow("guarani tilde") << QString::fromUtf8("guenohẽ") << "guenohe";
        QTest::newRow("aymara") << QString::fromUtf8("yuxch'a") << "yuxcha";
        QTest::newRow("kiche") << QString::fromUtf8("tzʼibʼaj") << "tzibaj";
        QTest::newRow("glottal stop") << QString::fromUtf8("kaʔu") << "kau";
        QTest::newRow("latin") << QString::fromUtf8("cōnsēdandus") << "consedandus";
        QTest::newRow("old norse") << QString::fromUtf8("Þórr") << "thorr";
        QTest::newRow("old english") << QString::fromUtf8("hǣr") << "haer";
        QTest::newRow("greek") << QString::fromUtf8("λόγος") << "";
        QTest::newRow("hieroglyph") << QString::fromUtf8("𓂀") << "";
        QTest::newRow("cherokee") << QString::fromUtf8("ᏣᎳᎩ") << "";
        QTest::newRow("hebrew") << QString::fromUtf8("שלום") << "";
    }

    void testPlainLetters()
    {
        QFETCH(QString, word);
        QFETCH(QString, expected);
        QCOMPARE(WordListImporter::toPlainLetters(word), expected);
    }

    void testText()
    {
        const auto text = QString::fromUtf8("Mari mari, lamngen! Mari... 123 ¿Chumleymi? El küme antü.");
        auto result = WordListImporter::extract(text, true);
        QCOMPARE(result.words, QStringList({"antu", "chumleymi", "kume", "lamngen", "mari"}));
        QCOMPARE(result.discarded, 1); // "el"
        result = WordListImporter::extract(text, false);
        QVERIFY(result.words.contains(QString::fromUtf8("küme")));
    }

    void testOtherScripts()
    {
        const auto text = QString::fromUtf8("ἐν ἀρχῇ ἦν ὁ λόγος");
        QVERIFY(WordListImporter::extract(text, true).words.isEmpty());
        QCOMPARE(WordListImporter::extract(text, false).words.size(), 5);
    }

    void testHunspell()
    {
        const auto result = WordListImporter::extract("3\navster/q\nianto/AP\nfurnix\n", true);
        QCOMPARE(result.words, QStringList({"avster", "furnix", "ianto"}));
    }

    void testTableUsesFirstColumn()
    {
        QString text;
        for (const auto* word : {"alwe", "antu", "kume", "lafken", "mapu", "narki", "pillan", "ruka", "wenu", "zomo"}) {
            text += QString("%1\ttranslation\n").arg(word);
        }
        const auto result = WordListImporter::extract(text, true);
        QCOMPARE(result.words.size(), 10);
        QVERIFY(!result.words.contains("translation"));
    }

    void testEncodings()
    {
        const auto word = QString::fromUtf8("ñandú");
        QCOMPARE(WordListImporter::readText(writeFile("a.txt", word.toUtf8())), word);
        QCOMPARE(WordListImporter::readText(writeFile("b.txt", word.toLatin1())), word);
        QCOMPARE(WordListImporter::readText(
                     writeFile("c.txt", QStringEncoder(QStringEncoder::Utf16LE, QStringEncoder::Flag::WriteBom)(word))),
                 word);
        QString error;
        WordListImporter::readText(m_dir.filePath("missing.txt"), &error);
        QVERIFY(!error.isEmpty());
    }

    void testNames()
    {
        QCOMPARE(WordListImporter::suggestedName(QString::fromUtf8("/x/Diccionario Selk'nam (1915).txt")),
                 QString("diccionario-selk-nam-1915"));
        for (const auto* name : {"", "a:b", "a]b", "../a", "a/b", "a b", "-a"}) {
            QVERIFY2(!WordListImporter::isValidName(name), name);
            QVERIFY2(!WordListImporter::save(name, {"x"}), name);
        }
    }

    void testDialog()
    {
        ImportWordListDialog dialog(manyWords(), "Yagan");
        auto* ok = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        auto* name = dialog.findChild<QLineEdit*>("editName");
        QVERIFY(ok->isEnabled());
        name->setText("bad:name");
        QVERIFY(!ok->isEnabled());
        name->setText("Yagan");
        dialog.accept();
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));

        TemplateGenerator generator;
        QVERIFY(generator.setTemplate("[Word:YAGAN]"));
        QCOMPARE(generator.entropy(), std::log2(130.0));
    }

    void testDialogNeedsEnoughWords()
    {
        ImportWordListDialog dialog("solo cinco palabras muy cortas", "few");
        QVERIFY(!dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled());
    }

    void testMaskedKey()
    {
        const QByteArray secret("0123456789abcdef0123456789abcdef");
        MaskedKey key;
        QVERIFY(key.isEmpty());
        key.assign(secret);
        for (int i = 0; i < 10; ++i) {
            QCOMPARE(key.reveal(), secret); // the mask changes every time
        }
        key.clear();
        QVERIFY(key.isEmpty());
        QVERIFY(key.reveal().isEmpty());
        QCOMPARE(MaskedKey(32).reveal(), QByteArray(32, '\0'));
    }
};

int main(int argc, char* argv[])
{
    Application app(argc, argv);
    app.applyTheme();
    TestWordListImporter test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestWordListImporter.moc"
