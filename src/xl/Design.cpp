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

#include "Design.h"

#include "core/Config.h"
#include "core/Resources.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QSettings>

// Resources in a static library have to be registered by hand, and outside any namespace
static void initResources()
{
    Q_INIT_RESOURCE(xl);
}

const QString Design::SystemFont = QStringLiteral("system");

namespace
{
    const QString DesignKey = QStringLiteral("Appearance/Design");
    const QString FontKey = QStringLiteral("Appearance/Font");
    const QString MonoFontKey = QStringLiteral("Appearance/MonoFont");

    void addFonts(const QString& folder)
    {
        const QDir dir(folder);
        for (const auto& file : dir.entryList({"*.ttf", "*.otf", "*.ttc"}, QDir::Files)) {
            QFontDatabase::addApplicationFont(dir.filePath(file));
        }
    }

    void loadFonts()
    {
        static bool loaded = false;
        if (loaded) {
            return;
        }
        loaded = true;
        addFonts(resources()->dataPath(QStringLiteral("fonts")));
        addFonts(Design::settingsPath(QStringLiteral("fonts")));
#ifdef Q_OS_WIN
        // Office downloads Aptos here, only for its own programs
        const auto cloudFonts = qEnvironmentVariable("LOCALAPPDATA") + "/Microsoft/FontCache/4/CloudFonts/";
        for (const auto* name : {"Aptos", "Aptos Mono", "Aptos Serif", "Aptos Display"}) {
            if (!QFontDatabase::hasFamily(name)) {
                addFonts(cloudFonts + name);
            }
        }
#endif
    }
} // namespace

QString Design::settingsPath(const QString& name)
{
    return QFileInfo(config()->getFileName()).absolutePath() + '/' + name;
}

QVariant Design::setting(const QString& key, const QVariant& defaultValue)
{
    return QSettings(settingsPath(QStringLiteral("keepassxl-extras.ini")), QSettings::IniFormat)
        .value(key, defaultValue);
}

void Design::setSetting(const QString& key, const QVariant& value)
{
    QSettings(settingsPath(QStringLiteral("keepassxl-extras.ini")), QSettings::IniFormat).setValue(key, value);
}

const QList<Design>& Design::all()
{
    // Colors: window, inactive window, base, raised, hover, border, text, muted, disabled, accent, accent when
    // hovered, on the accent, selection, link. TestDesign checks that the text can be read on all of them.
    static const QList<Design> designs = {
        {"graphite",
         QT_TRANSLATE_NOOP("AppearanceDialog", "Graphite"),
         QT_TRANSLATE_NOOP("AppearanceDialog", "Sober, with green accents"),
         "",
         7,
         1,
         4,
         6,
         {"#141a21", "#161c23", "#0f141a", "#1f2832", "#2a3541", "#2c3743", "#e3e9ef", "#8c99a7", "#56616d", "#1fb886",
          "#29cf98", "#04140e", "#173b33", "#4fe0b0"},
         {"#f3f5f7", "#f6f8f9", "#ffffff", "#ffffff", "#e8edf1", "#d3dbe2", "#1a2430", "#5f6b77", "#a3adb7", "#0b8260",
          "#0a7354", "#ffffff", "#d3f0e5", "#0a7354"}},
        {"ocean",
         QT_TRANSLATE_NOOP("AppearanceDialog", "Ocean"),
         QT_TRANSLATE_NOOP("AppearanceDialog", "Blue, rounded and with more space"),
         "Manrope",
         12,
         1,
         7,
         8,
         {"#0f1b2d", "#111e31", "#0b1524", "#1a2a42", "#243855", "#263a57", "#e4edf8", "#90a4bf", "#566a86", "#5aa9ff",
          "#7dbcff", "#04162b", "#1b3c63", "#8ac4ff"},
         {"#eef4fb", "#f1f6fc", "#ffffff", "#ffffff", "#e0ebf7", "#cbdaea", "#13263d", "#55687e", "#9fb0c3", "#1b66c4",
          "#1557aa", "#ffffff", "#d4e6fb", "#1557aa"}},
        {"paper",
         QT_TRANSLATE_NOOP("AppearanceDialog", "Paper"),
         QT_TRANSLATE_NOOP("AppearanceDialog", "Warm, with a serif typeface"),
         "IBM Plex Serif",
         3,
         1,
         5,
         6,
         {"#211c18", "#241f1a", "#1a1613", "#2e2722", "#3b322b", "#40362e", "#efe6d9", "#ab9d8b", "#6c6054", "#e08a5b",
          "#eb9f75", "#221207", "#4a3225", "#f0a881"},
         {"#f5efe4", "#f7f2e8", "#fffcf6", "#faf6ee", "#ebe2d1", "#d9ccb6", "#33291f", "#6f6151", "#b3a591", "#a2461c",
          "#8a3a15", "#ffffff", "#f3dcc9", "#8a3a15"}},
        {"terminal",
         QT_TRANSLATE_NOOP("AppearanceDialog", "Terminal"),
         QT_TRANSLATE_NOOP("AppearanceDialog", "Monospaced, with square corners"),
         "JetBrains Mono",
         0,
         1,
         3,
         5,
         {"#060a07", "#070b08", "#020403", "#0c140e", "#13241a", "#1f4a2f", "#b6f5c6", "#6cab7e", "#3c5d46", "#39e075",
          "#6cf09b", "#021007", "#0f3a20", "#6cf09b"},
         {"#eceee8", "#eff1eb", "#fafbf7", "#f5f6f1", "#dde1d7", "#9aa394", "#16201a", "#50604f", "#98a294", "#17633a",
          "#10502d", "#ffffff", "#cfe6d4", "#10502d"}},
        {"aurora",
         QT_TRANSLATE_NOOP("AppearanceDialog", "Aurora"),
         QT_TRANSLATE_NOOP("AppearanceDialog", "Violet, soft and modern"),
         "Inter",
         10,
         1,
         6,
         7,
         {"#1a1626", "#1d192a", "#13101d", "#272138", "#342c4a", "#382f4f", "#ece7f7", "#a297b8", "#655b7c", "#b18cff",
          "#c4a8ff", "#160a2e", "#3a2c63", "#cbb2ff"},
         {"#f5f2fb", "#f7f5fc", "#ffffff", "#ffffff", "#ebe4f8", "#dad0ec", "#241b38", "#675b7d", "#afa4c2", "#6a3fc9",
          "#5a33b0", "#ffffff", "#e6dafb", "#5a33b0"}},
        {"contrast",
         QT_TRANSLATE_NOOP("AppearanceDialog", "High contrast"),
         QT_TRANSLATE_NOOP("AppearanceDialog", "Thick borders and a typeface made for low vision"),
         "Atkinson Hyperlegible",
         4,
         2,
         6,
         7,
         {"#000000", "#000000", "#000000", "#0d0d0d", "#2b2b2b", "#c9c9c9", "#ffffff", "#e0e0e0", "#9a9a9a", "#ffd60a",
          "#ffe45c", "#000000", "#003a75", "#ffe45c"},
         {"#ffffff", "#ffffff", "#ffffff", "#ffffff", "#e2e2e2", "#1a1a1a", "#000000", "#2e2e2e", "#6b6b6b", "#0036a8",
          "#00267a", "#ffffff", "#cfe0ff", "#00267a"}},
    };
    return designs;
}

const Design& Design::current()
{
    const auto id = setting(DesignKey).toString();
    for (const auto& design : all()) {
        if (id == QLatin1String(design.id)) {
            return design;
        }
    }
    return all().first();
}

void Design::setCurrent(const QString& id)
{
    setSetting(DesignKey, id);
}

QPalette Design::palette(QPalette palette, bool isDark) const
{
    const auto& c = isDark ? dark : light;
    auto set = [&](QPalette::ColorRole role, const char* active, const char* disabled) {
        palette.setColor(QPalette::Active, role, QColor(active));
        palette.setColor(QPalette::Inactive, role, QColor(active));
        palette.setColor(QPalette::Disabled, role, QColor(disabled));
    };
    set(QPalette::Window, c.window, c.window);
    palette.setColor(QPalette::Inactive, QPalette::Window, QColor(c.windowInactive));
    set(QPalette::WindowText, c.text, c.textDisabled);
    set(QPalette::Base, c.base, c.window);
    set(QPalette::AlternateBase, c.window, c.window);
    set(QPalette::Text, c.text, c.textDisabled);
    set(QPalette::PlaceholderText, c.textMuted, c.textDisabled);
    set(QPalette::Button, c.raised, c.window);
    set(QPalette::ButtonText, c.text, c.textDisabled);
    set(QPalette::BrightText, c.onAccent, c.window);
    set(QPalette::Highlight, c.accent, c.border);
    set(QPalette::HighlightedText, c.onAccent, c.textDisabled);
    set(QPalette::Link, c.link, c.textDisabled);
    set(QPalette::LinkVisited, c.link, c.textDisabled);
    set(QPalette::ToolTipBase, c.raised, c.raised);
    set(QPalette::ToolTipText, c.text, c.text);
    set(QPalette::Light, c.raised, c.window);
    set(QPalette::Midlight, c.hover, c.window);
    set(QPalette::Mid, c.border, c.border);
    palette.setColor(QPalette::All, QPalette::Dark, isDark ? QColor(c.base).darker(120) : QColor(c.border).darker(115));
    palette.setColor(
        QPalette::All, QPalette::Shadow, isDark ? QColor(c.base).darker(160) : QColor(c.border).darker(140));
    return palette;
}

QString Design::styleSheet(bool isDark) const
{
    initResources();
    QFile file(QStringLiteral(":/xl/modern.qss"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning("Failed to load the KeePassXL stylesheet.");
        return {};
    }
    cornerRadius = radius;

    const auto& c = isDark ? dark : light;
    auto sheet = QString::fromUtf8(file.readAll());
    // Longer names first, because some start with another one
    const QList<QPair<QString, QString>> values = {
        {"@window", c.window},
        {"@base", c.base},
        {"@raised", c.raised},
        {"@hover", c.hover},
        {"@borderWidth", QString::number(border) + "px"},
        {"@border", c.border},
        {"@textMuted", c.textMuted},
        {"@textDisabled", c.textDisabled},
        {"@text", c.text},
        {"@accentHover", c.accentHover},
        {"@accent", c.accent},
        {"@onAccent", c.onAccent},
        {"@selection", c.selection},
        {"@link", c.link},
        {"@radiusCard", QString::number(radius ? radius + 3 : 0) + "px"},
        {"@radiusSmall", QString::number(radius / 2) + "px"},
        {"@radius", QString::number(radius) + "px"},
        {"@row", QString::number(row) + "px"},
        {"@buttonHeight", QString::number(buttonHeight) + "px"},
        {"@buttonWidth", QString::number(buttonHeight * 2 + 2) + "px"},
    };
    for (const auto& value : values) {
        sheet.replace(value.first, value.second);
    }
    return sheet;
}

QString Design::fontFamily()
{
    return setting(FontKey).toString();
}

void Design::setFontFamily(const QString& family)
{
    setSetting(FontKey, family);
}

QString Design::monoFamily()
{
    return setting(MonoFontKey).toString();
}

void Design::setMonoFamily(const QString& family)
{
    setSetting(MonoFontKey, family);
}

void Design::applyFont(QFont& font)
{
    loadFonts();
    // The first time it is still the system's
    static const auto system = font.families();
    auto family = fontFamily();
    if (family.isEmpty()) {
        family = QString::fromLatin1(current().font);
    }
    // Also if it was uninstalled
    if (family.isEmpty() || family == SystemFont || !QFontDatabase::hasFamily(family)) {
        font.setFamilies(system);
    } else {
        // The system's after it, for the letters that it doesn't have
        font.setFamilies(QStringList{family} + system);
#ifdef Q_OS_WIN
        // Rounding the letters to whole pixels almost removes the spaces of some typefaces, such as Manrope
        font.setHintingPreference(QFont::PreferNoHinting);
#endif
    }
}

void Design::applyMonoFont(QFont& font)
{
    const auto family = monoFamily();
    if (!family.isEmpty() && QFontDatabase::hasFamily(family)) {
        font.setFamilies({family});
    }
}

QStringList Design::addFontFile(const QString& path)
{
    // Tried before copying it
    const auto id = QFontDatabase::addApplicationFont(path);
    if (id < 0) {
        return {};
    }
    const auto families = QFontDatabase::applicationFontFamilies(id);
    const auto folder = settingsPath(QStringLiteral("fonts"));
    const auto target = folder + '/' + QFileInfo(path).fileName();
    if (QFileInfo(path).absoluteFilePath() != QFileInfo(target).absoluteFilePath()) {
        QDir().mkpath(folder);
        QFile::remove(target);
        if (!QFile::copy(path, target)) {
            return {};
        }
    }
    return families;
}
