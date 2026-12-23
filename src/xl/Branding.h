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

#ifndef KEEPASSXL_BRANDING_H
#define KEEPASSXL_BRANDING_H

#include <QLabel>

/**
 * Points upstream's repository links at KeePassXL when a dialog opens. Doing it
 * here keeps the .ui file and its translations identical to upstream.
 */
inline void applyKeePassXLLinks(QWidget* widget)
{
    for (auto* label : widget->findChildren<QLabel*>()) {
        auto text = label->text();
        if (text.contains("github.com/keepassxreboot/keepassxc/")) {
            label->setText(text.replace("github.com/keepassxreboot/keepassxc/", "github.com/DevGn0m3/KeePassXL/"));
        }
    }
}

#endif // KEEPASSXL_BRANDING_H
