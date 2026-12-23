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

#include "xl/TemplateGenerator.h"

#include "core/Config.h"
#include "core/Resources.h"
#include "crypto/Crypto.h"

#include <QDir>
#include <QHash>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>

class TestTemplateGenerator : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    void writeList(const QString& name, const QStringList& words)
    {
        QDir().mkpath(resources()->userWordlistPath(""));
        QFile file(resources()->userWordlistPath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(words.join('\n').toUtf8());
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        Config::createConfigFromFile(m_dir.filePath("keepassxc.ini"), {});
        writeList("tiny.txt", {"pan", "panadero", "sol"});
        writeList("suffix.txt", {"adero", "luz"});
        writeList("case.txt", {"Casa", "casa", "mesa"});
        writeList("numbered.txt", {"11111 uno", "11112 dos"});
        writeList("same.txt", {"a", "aa", "aaa"});
    }

    void testBundledLists()
    {
        for (const auto& name : {"en", "es", "de", "fr", "it", "pt-br", "ca", "en-adjectives", "en-nouns",
                                 "quechua", "guarani", "aymara", "nahuatl", "kiche", "bororo", "tupinamba", "latin",
                                 "ancient-greek", "gothic", "old-norse", "old-english", "akkadian"}) {
            QVERIFY2(TemplateGenerator::availableWordLists().contains(name), name);
            TemplateGenerator generator;
            QVERIFY2(generator.setTemplate(QString("[Word:%1]").arg(name)), name);
            QVERIFY2(generator.entropy() > 9.5, name);
        }
        TemplateGenerator generator;
        QVERIFY(generator.setTemplate("[word:es]"));
        QCOMPARE(generator.entropy(), 13.0); // 8192 words
    }

    void testDefaultTemplate()
    {
        TemplateGenerator generator;
        QVERIFY(generator.setTemplate(TemplateGenerator::DefaultTemplate));
        QVERIFY(generator.entropy() >= TemplateGenerator::RecommendedBits);
        QCOMPARE(generator.ambiguityLoss(), 0.0);
        QCOMPARE(generator.groverBits(), generator.entropy() / 2);
        QVERIFY(generator.generate() != generator.generate());
    }

    void testFormat()
    {
        TemplateGenerator generator;
        QVERIFY(generator.setTemplate("[[x] [Word:numbered:upper]-[Pattern:dluas][Any:+=]"));
        const QRegularExpression expected("^\\[x\\] (UNO|DOS)-[0-9][a-z][A-Z][0-9a-zA-Z][^0-9a-zA-Z\\s][+=]$");
        for (int i = 0; i < 200; ++i) {
            const auto text = generator.generate();
            QVERIFY2(expected.match(text).hasMatch(), qPrintable(text));
        }
    }

    void testErrors_data()
    {
        QTest::addColumn<QString>("text");
        for (const auto& text : {"",
                                 "only text",
                                 "[Word:es",
                                 "[Word:missing]",
                                 "[Word:../keepassxc]",
                                 "[Word:es:wat]",
                                 "[Word:es:]",
                                 "[Pattern:dz]",
                                 "[Pattern:]",
                                 "[Any:aa]",
                                 "[Foo:x]"}) {
            QTest::newRow(*text ? text : "empty") << QString(text);
        }
    }

    void testErrors()
    {
        QFETCH(QString, text);
        TemplateGenerator generator;
        QVERIFY(generator.setTemplate("[Pattern:d]"));
        QVERIFY(!generator.setTemplate(text));
        QVERIFY(!generator.isValid());
        QVERIFY(!generator.errorString().isEmpty());
        QCOMPARE(generator.entropy(), 0.0);
        QVERIFY(generator.generate().isEmpty());
    }

    void testFixedTextIsNotEntropy()
    {
        TemplateGenerator plain;
        TemplateGenerator padded;
        QVERIFY(plain.setTemplate("[Pattern:dd]"));
        QVERIFY(padded.setTemplate("my secret structure [Pattern:dd]!"));
        QCOMPARE(plain.entropy(), padded.entropy());
        QCOMPARE(plain.entropy(), std::log2(100.0));
    }

    void testCaseCollisions()
    {
        TemplateGenerator generator;
        QVERIFY(generator.setTemplate("[Word:case]"));
        QCOMPARE(generator.entropy(), std::log2(3.0));
        QVERIFY(generator.setTemplate("[Word:case:lower]"));
        QCOMPARE(generator.entropy(), 1.0);
    }

    // The reported entropy may never exceed the real min-entropy of the output
    void testBoundAgainstEnumeration_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("combinations");
        QTest::addColumn<bool>("exact");
        QTest::newRow("words run together") << "[Word:tiny][Word:suffix]" << 6 << false;
        QTest::newRow("separated") << "[Word:tiny]-[Word:suffix]" << 6 << true;
        QTest::newRow("repeated letters") << "[Word:same][Word:same][Word:same]" << 27 << false;
        QTest::newRow("separator inside words") << "[Word:same]a[Word:same]" << 9 << false;
        QTest::newRow("fixed width first") << "[Pattern:d][Word:tiny]" << 30 << true;
    }

    void testBoundAgainstEnumeration()
    {
        QFETCH(QString, text);
        QFETCH(int, combinations);
        QFETCH(bool, exact);

        TemplateGenerator generator;
        QVERIFY(generator.setTemplate(text));
        QHash<QString, int> seen;
        const int samples = 60000;
        for (int i = 0; i < samples; ++i) {
            ++seen[generator.generate()];
        }
        int most = 0;
        for (const auto count : std::as_const(seen)) {
            most = qMax(most, count);
        }
        // Snap the frequency to a whole number of combinations to drop sampling noise
        const auto multiplicity = std::round(static_cast<double>(most) / samples * combinations);
        const auto minEntropy = std::log2(combinations / multiplicity);
        QVERIFY2(generator.entropy() <= minEntropy + 1e-9,
                 qPrintable(QString("%1 > %2").arg(generator.entropy()).arg(minEntropy)));
        QCOMPARE(generator.ambiguityLoss() == 0.0, exact);
        if (exact) {
            QCOMPARE(generator.entropy(), minEntropy);
        }
    }
};

QTEST_GUILESS_MAIN(TestTemplateGenerator)
#include "TestTemplateGenerator.moc"
