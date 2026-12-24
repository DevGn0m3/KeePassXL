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

#ifndef KEEPASSXL_DESIGN_H
#define KEEPASSXL_DESIGN_H

#include <QFont>
#include <QList>
#include <QPalette>
#include <QString>
#include <QStringList>
#include <QVariant>

/**
 * The look of the program: colors, shapes and typeface. Each one has a dark and a
 * light version, so it works together with upstream's choice of theme.
 */
struct Design
{
    struct Colors
    {
        const char* window; // behind everything
        const char* windowInactive;
        const char* base; // lists and text fields
        const char* raised; // buttons, menus and cards
        const char* hover;
        const char* border;
        const char* text;
        const char* textMuted;
        const char* textDisabled;
        const char* accent;
        const char* accentHover;
        const char* onAccent;
        const char* selection; // selected rows, softer than the accent
        const char* link;
    };

    const char* id;
    const char* name;
    const char* description;
    const char* font; // empty: the system's
    int radius;
    int border;
    int row; // space around the text of a row
    int buttonHeight; // space around the text of a button
    Colors dark;
    Colors light;

    static const QList<Design>& all();
    static const Design& current();
    static void setCurrent(const QString& id);

    QPalette palette(QPalette base, bool isDark) const;
    QString styleSheet(bool isDark) const;

    /// Used by BaseStyle, for what a stylesheet doesn't reach
    static inline qreal cornerRadius = 7;

    /// An empty family is the one of the design. SystemFont is the system's.
    static const QString SystemFont;
    static QString fontFamily();
    static void setFontFamily(const QString& family);
    static QString monoFamily();
    static void setMonoFamily(const QString& family);
    static void applyFont(QFont& font);
    static void applyMonoFont(QFont& font);
    /// Copy a font to KeePassXL's folder. Returns its families, or nothing if it isn't one.
    static QStringList addFontFile(const QString& path);

    /// Folder of the settings, with a name inside
    static QString settingsPath(const QString& name);
    static QVariant setting(const QString& key, const QVariant& defaultValue = {});
    static void setSetting(const QString& key, const QVariant& value);
};

#endif // KEEPASSXL_DESIGN_H
