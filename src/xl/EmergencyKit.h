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

#ifndef KEEPASSXL_EMERGENCYKIT_H
#define KEEPASSXL_EMERGENCYKIT_H

#include <QCoreApplication>
#include <QString>

class Database;
class QWidget;

/**
 * A page to print, with what is needed to open the database if its owner forgets the
 * password or isn't there. It has no secrets: there are lines to write them by hand,
 * so that they are never in a file or in the memory of a printer.
 */
class EmergencyKit
{
    Q_DECLARE_TR_FUNCTIONS(EmergencyKit)

public:
    static QString html(const Database& db);
    static bool savePdf(const Database& db, const QString& path);
    /// Asks where to save it, and opens it to be printed
    static void offer(const Database& db, QWidget* parent);
};

#endif // KEEPASSXL_EMERGENCYKIT_H
