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

#ifndef KEEPASSXL_SAVEDLOGIN_H
#define KEEPASSXL_SAVEDLOGIN_H

#include <QString>
#include <QStringList>

class Database;
class Entry;

/**
 * Tells KeePassXL-Browser whether a login that was just used is already stored,
 * so that it only offers to save what is new.
 */
struct SavedLogin
{
    enum Status
    {
        None,
        Saved, ///< With this user and password, for this site
        Elsewhere ///< With this user and password, for another address of the same domain
    };

    Status status = None;
    Entry* entry = nullptr;
    QString site; ///< Where it is stored, for Elsewhere

    /**
     * @param keys identifiers of the browsers connected to the database, for folders restricted to one
     * @param login may be empty if the browser couldn't tell the user
     */
    static SavedLogin
    find(const Database* db, const QStringList& keys, const QString& url, const QString& login, const QString& password);

    /**
     * Whether one more question may be answered. A program that got to connect as a
     * browser could otherwise try passwords here as fast as it can.
     */
    static bool mayAsk();
    static void countMiss();
    static constexpr int MaxMisses = 30; ///< In any minute

    /// Secure addresses, or any if the entry has no secure one
    bool canAddSite(const QString& url) const;
    /// Add an address to an entry found Elsewhere
    void addSite(const QString& url) const;
};

#endif // KEEPASSXL_SAVEDLOGIN_H
