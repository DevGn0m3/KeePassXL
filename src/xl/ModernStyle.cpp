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

#include "ModernStyle.h"

#include <QFile>
#include <QHeaderView>
#include <QPushButton>
#include <QTreeView>

// Resources in a static library have to be registered by hand, and outside any namespace
static void initResources()
{
    Q_INIT_RESOURCE(xl);
}

namespace
{
    struct Colors
    {
        const char* window; // behind everything
        const char* windowInactive;
        const char* base; // lists and text fields
        const char* alternate; // every other row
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

    constexpr Colors Dark = {"#141a21", "#161c23", "#0f141a", "#121820", "#1f2832", "#2a3541", "#2c3743", "#e3e9ef",
                             "#8c99a7", "#56616d", "#1fb886", "#29cf98", "#04140e", "#173b33", "#4fe0b0"};
    constexpr Colors Light = {"#f3f5f7", "#f6f8f9", "#ffffff", "#f8fafb", "#ffffff", "#e8edf1", "#d3dbe2", "#1a2430",
                              "#66737f", "#a3adb7", "#0b8f66", "#0a7f5b", "#ffffff", "#d3f0e5", "#0a7f5b"};

    QPalette makePalette(QPalette palette, const Colors& c)
    {
        auto set = [&](QPalette::ColorRole role, const char* active, const char* disabled) {
            palette.setColor(QPalette::Active, role, QColor(active));
            palette.setColor(QPalette::Inactive, role, QColor(active));
            palette.setColor(QPalette::Disabled, role, QColor(disabled));
        };
        set(QPalette::Window, c.window, c.window);
        palette.setColor(QPalette::Inactive, QPalette::Window, QColor(c.windowInactive));
        set(QPalette::WindowText, c.text, c.textDisabled);
        set(QPalette::Base, c.base, c.window);
        set(QPalette::AlternateBase, c.alternate, c.window);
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
        return palette;
    }

    QString makeStyleSheet(const Colors& c)
    {
        initResources();
        QFile file(QStringLiteral(":/xl/modern.qss"));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            qWarning("Failed to load the KeePassXL stylesheet.");
            return {};
        }
        auto sheet = QString::fromUtf8(file.readAll());
        // Longer names first, because some start with another one
        const QList<QPair<QString, const char*>> values = {{"@window", c.window},
                                                           {"@base", c.base},
                                                           {"@raised", c.raised},
                                                           {"@hover", c.hover},
                                                           {"@border", c.border},
                                                           {"@textMuted", c.textMuted},
                                                           {"@textDisabled", c.textDisabled},
                                                           {"@text", c.text},
                                                           {"@accentHover", c.accentHover},
                                                           {"@accent", c.accent},
                                                           {"@onAccent", c.onAccent},
                                                           {"@selection", c.selection},
                                                           {"@link", c.link}};
        for (const auto& value : values) {
            sheet.replace(value.first, QLatin1String(value.second));
        }
        return sheet;
    }

    // Rows, and their selection, reach the edge of the window
    void adjust(QWidget* widget)
    {
        if (const auto* button = qobject_cast<QPushButton*>(widget); button && button->menu()) {
            widget->setProperty("hasMenu", true);
        }
        if (widget->inherits("EntryView")) {
            static_cast<QTreeView*>(widget)->header()->setStretchLastSection(true);
        }
    }
} // namespace

QPalette ModernDarkStyle::standardPalette() const
{
    auto palette = makePalette(DarkStyle::standardPalette(), Dark);
    palette.setColor(QPalette::All, QPalette::Dark, QColor(0x0b0f14));
    palette.setColor(QPalette::All, QPalette::Shadow, QColor(0x07090c));
    return palette;
}

QString ModernDarkStyle::getAppStyleSheet() const
{
    return makeStyleSheet(Dark);
}

// Skips upstream's own window colors
void ModernDarkStyle::polish(QWidget* widget)
{
    BaseStyle::polish(widget);
    adjust(widget);
}

QPalette ModernLightStyle::standardPalette() const
{
    auto palette = makePalette(LightStyle::standardPalette(), Light);
    palette.setColor(QPalette::All, QPalette::Dark, QColor(0xb4bfc9));
    palette.setColor(QPalette::All, QPalette::Shadow, QColor(0x93a0ac));
    return palette;
}

QString ModernLightStyle::getAppStyleSheet() const
{
    return makeStyleSheet(Light);
}

void ModernLightStyle::polish(QWidget* widget)
{
    BaseStyle::polish(widget);
    adjust(widget);
}
