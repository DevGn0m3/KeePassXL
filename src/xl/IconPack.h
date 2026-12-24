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

#ifndef KEEPASSXL_ICONPACK_H
#define KEEPASSXL_ICONPACK_H

#include <QIcon>
#include <QString>
#include <QStringList>

/**
 * Icons from a collection of SVG files that the user has, such as Font Awesome Pro,
 * in place of KeePassXL's. The ones needed are copied to the settings folder: they
 * are never part of the program, because most licenses don't allow to redistribute them.
 */
namespace IconPack
{
    /// Styles in a collection: folders with SVG files. Empty if there are none.
    QStringList styles(const QString& folder);

    struct Result
    {
        int used = 0;
        int total = 0;
    };
    /// Start using a style of a collection
    Result install(const QString& folder, const QString& style);
    /// Go back to KeePassXL's icons
    void remove();
    bool isInstalled();

    /// What was chosen last
    QString folder();
    QString style();

    /// An icon that changes with the pack while the program runs
    QIcon wrap(const QString& name, const QIcon& original);
    /// For tests: icons that a pack can replace
    QStringList names();
} // namespace IconPack

#endif // KEEPASSXL_ICONPACK_H
