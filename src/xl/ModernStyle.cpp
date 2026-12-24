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

#include "Design.h"

#include <QHeaderView>
#include <QPushButton>
#include <QTreeView>

namespace
{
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
    return Design::current().palette(DarkStyle::standardPalette(), true);
}

QString ModernDarkStyle::getAppStyleSheet() const
{
    return Design::current().styleSheet(true);
}

// Skips upstream's own window colors
void ModernDarkStyle::polish(QWidget* widget)
{
    BaseStyle::polish(widget);
    adjust(widget);
}

QPalette ModernLightStyle::standardPalette() const
{
    return Design::current().palette(LightStyle::standardPalette(), false);
}

QString ModernLightStyle::getAppStyleSheet() const
{
    return Design::current().styleSheet(false);
}

void ModernLightStyle::polish(QWidget* widget)
{
    BaseStyle::polish(widget);
    adjust(widget);
}
