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
#include "core/Config.h"
#include "xl/Design.h"
#include "xl/IconPack.h"

#include <QDir>
#include <QFontDatabase>
#include <QFontInfo>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

class TestDesign : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    static double luminance(const QColor& color)
    {
        const auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
    }

    // As WCAG defines it
    static double contrast(const char* a, const char* b)
    {
        const auto x = luminance(QColor(a)), y = luminance(QColor(b));
        return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
    }

    void writeIcon(const QString& path, const QByteArray& color = "currentColor")
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 640 640\"><path fill=\"" + color
                   + "\" d=\"M0 0H640V640H0z\"/></svg>");
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        Config::createConfigFromFile(m_dir.filePath("keepassxl.ini"));
    }

    void testReadable_data()
    {
        QTest::addColumn<int>("index");
        QTest::addColumn<bool>("isDark");
        for (int i = 0; i < Design::all().size(); ++i) {
            QTest::addRow("%s dark", Design::all()[i].id) << i << true;
            QTest::addRow("%s light", Design::all()[i].id) << i << false;
        }
    }

    void testReadable()
    {
        QFETCH(int, index);
        QFETCH(bool, isDark);
        const auto& design = Design::all()[index];
        const auto& c = isDark ? design.dark : design.light;
        const double needed = design.id == QLatin1String("contrast") ? 7.0 : 4.5;
        const QList<QPair<const char*, const char*>> pairs = {{c.text, c.window},
                                                              {c.text, c.base},
                                                              {c.text, c.raised},
                                                              {c.text, c.hover},
                                                              {c.text, c.selection},
                                                              {c.textMuted, c.window},
                                                              {c.textMuted, c.base},
                                                              {c.onAccent, c.accent},
                                                              {c.onAccent, c.accentHover},
                                                              {c.link, c.window},
                                                              {c.link, c.raised}};
        for (const auto& pair : pairs) {
            const auto value = contrast(pair.first, pair.second);
            QVERIFY2(value >= needed, qPrintable(QString("%1 on %2: %3").arg(pair.first, pair.second).arg(value)));
        }

        const auto sheet = design.styleSheet(isDark);
        QVERIFY(!sheet.isEmpty());
        QVERIFY2(!sheet.contains('@'), qPrintable(sheet.mid(sheet.indexOf('@'), 30)));
        QCOMPARE(Design::cornerRadius, design.radius);
    }

    void testFonts()
    {
        QFont system = QGuiApplication::font();
        const auto before = system.families();
        for (const auto& design : Design::all()) {
            Design::setCurrent(design.id);
            QFont font = QGuiApplication::font();
            Design::applyFont(font);
            if (*design.font) {
                QVERIFY2(QFontDatabase::hasFamily(design.font), design.font);
                QCOMPARE(font.families().first(), QString(design.font));
            } else {
                QCOMPARE(font.families(), before);
            }
        }

        // What the user chooses comes first, unless it is gone
        QFont font = QGuiApplication::font();
        Design::setFontFamily("JetBrains Mono");
        Design::applyFont(font);
        QCOMPARE(font.families().first(), QString("JetBrains Mono"));
        Design::setFontFamily("Not installed");
        Design::applyFont(font);
        QCOMPARE(font.families(), before);
        Design::setFontFamily(Design::SystemFont);
        Design::applyFont(font);
        QCOMPARE(font.families(), before);
        Design::setFontFamily({});

        QVERIFY(Design::addFontFile(m_dir.filePath("keepassxl-extras.ini")).isEmpty());
        QVERIFY(!QDir(m_dir.filePath("fonts")).exists());
        const auto file = QStringLiteral(KEEPASSX_TEST_DATA_DIR "/../../share/xl/fonts/Manrope-Bold.ttf");
        QCOMPARE(Design::addFontFile(file), QStringList("Manrope"));
        QVERIFY(QFile::exists(m_dir.filePath("fonts/Manrope-Bold.ttf")));
    }

    void testIconPack()
    {
        const auto pack = m_dir.filePath("pack");
        QVERIFY(IconPack::styles(pack).isEmpty());
        writeIcon(pack + "/svgs-full/regular/lock.svg");
        writeIcon(pack + "/svgs-full/regular/trash.svg");
        writeIcon(pack + "/svgs-full/fancy-regular/key.svg");
        writeIcon(pack + "/svgs-full/brands/github.svg");
        QCOMPARE(IconPack::styles(pack), QStringList({"fancy-regular", "regular"}));

        // One that tries to use up the memory
        QFile bad(pack + "/svgs-full/regular/tag.svg");
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("<!DOCTYPE svg [<!ENTITY a \"aaaa\">]><svg xmlns=\"http://www.w3.org/2000/svg\">&a;</svg>");
        bad.close();

        QPixmap original(16, 16);
        original.fill(Qt::red);
        const auto icon = IconPack::wrap("lock", QIcon(original));
        const auto pixel = [&] { return icon.pixmap(16, 16).toImage().pixelColor(8, 8); };
        QCOMPARE(pixel(), QColor(Qt::red));

        // What the style doesn't have comes from the plain one
        const auto result = IconPack::install(pack, "fancy-regular");
        QVERIFY(result.used > 2 && result.used < result.total);
        QVERIFY(IconPack::isInstalled());
        QVERIFY(QFile::exists(m_dir.filePath("icons/lock.svg")));
        QVERIFY(QFile::exists(m_dir.filePath("icons/entry-delete.svg")));
        QVERIFY(QFile::exists(m_dir.filePath("icons/password-copy.svg")));
        QVERIFY(!QFile::exists(m_dir.filePath("icons/tag.svg")));
        // The same icon changes, without a restart
        QCOMPARE(pixel(), QColor(Qt::black));

        // The collection isn't needed anymore
        QVERIFY(QDir(pack).removeRecursively());
        QCOMPARE(IconPack::install(pack, "regular").used, 0);
        QVERIFY(IconPack::isInstalled());

        IconPack::remove();
        QCOMPARE(pixel(), QColor(Qt::red));
        QVERIFY(!QDir(m_dir.filePath("icons")).exists());
    }

    // A name that changes upstream would silently lose its icon
    void testIconNames()
    {
        const QDir icons(QStringLiteral(KEEPASSX_TEST_DATA_DIR "/../../share/icons/application/scalable"));
        QStringList known;
        for (const auto& folder : icons.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            for (const auto& file : QDir(icons.filePath(folder)).entryList({"*.svg"})) {
                known << file.chopped(4);
            }
        }
        for (const auto& name : IconPack::names()) {
            QVERIFY2(known.contains(name), qPrintable(name));
        }
    }
};

QTEST_MAIN(TestDesign)
#include "TestDesign.moc"
