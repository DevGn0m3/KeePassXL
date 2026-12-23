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

#ifndef KEEPASSXL_IMPORTSETTINGS_H
#define KEEPASSXL_IMPORTSETTINGS_H

#include <QString>

/**
 * The first time KeePassXL runs, copies KeePassXC's settings and wordlists, if
 * there are any. From then on each program has its own.
 */
void importKeePassXCSettings();
// Copies the folder "source" into "target", renaming keepassxc*.ini. Does nothing if target has settings.
bool importSettingsFolder(const QString& source, const QString& target);

#endif // KEEPASSXL_IMPORTSETTINGS_H
