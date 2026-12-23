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

#ifndef KEEPASSXL_MODERNSTYLE_H
#define KEEPASSXL_MODERNSTYLE_H

#include "gui/styles/dark/DarkStyle.h"
#include "gui/styles/light/LightStyle.h"

// KeePassXL's look: upstream's styles with other colors, spacing and rounded corners

class ModernDarkStyle : public DarkStyle
{
    Q_OBJECT

public:
    QPalette standardPalette() const override;
    using DarkStyle::polish;
    void polish(QWidget* widget) override;

protected:
    QString getAppStyleSheet() const override;
};

class ModernLightStyle : public LightStyle
{
    Q_OBJECT

public:
    QPalette standardPalette() const override;
    using LightStyle::polish;
    void polish(QWidget* widget) override;

protected:
    QString getAppStyleSheet() const override;
};

#endif // KEEPASSXL_MODERNSTYLE_H
