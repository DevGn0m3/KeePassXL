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

#ifndef KEEPASSXL_DUPLICATEFINDER_H
#define KEEPASSXL_DUPLICATEFINDER_H

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

class Entry;
class Group;

/**
 * A place where a login is used, reduced to what matters to tell whether two
 * entries are for the same one.
 *
 *   https://www.site.com/login  ->  key "site.com",       domain "site.com"
 *   http://mail.site.com        ->  key "mail.site.com",  domain "site.com"
 *   android://...@com.site.app/ ->  key "android:com.site.app", domain "site.com"
 */
struct LoginSite
{
    QString key;
    QString domain;
    bool isApp = false;

    static LoginSite fromUrl(const QString& url);
    static QList<LoginSite> ofEntry(const Entry* entry);
    /// Users that differ only in case or spaces
    static QString normalizedUser(const QString& username);
};

struct DuplicateGroup
{
    enum Kind
    {
        Identical, ///< Same site, user and password, and nothing contradicts
        Mergeable, ///< Same login, but something else differs, so it needs a look
        Conflict ///< Same site and user, with another password, TOTP or passkey
    };
    enum Difference
    {
        Sites = 1,
        Apps = 2,
        Titles = 4,
        Notes = 8,
        Attachments = 16,
        Attributes = 32,
        Users = 64,
        AutoType = 128,
        Expiry = 256,
        Passwords = 512,
        Totps = 1024,
        Passkeys = 2048
    };

    Kind kind = Identical;
    int differences = 0;
    /// The first one is the best to keep
    QList<Entry*> entries;
};

class DuplicateFinder
{
public:
    /// Entries in the recycle bin or in folders shared with KeeShare are left out
    static QList<DuplicateGroup> find(const Group* root);

    /// What merge() would add to the entry that is kept
    struct Additions
    {
        QStringList urls;
        QStringList titles;
        QStringList attachments;
        QStringList attributes;
        QStringList tags;
        bool username = false;
        bool notes = false;
        bool totp = false;
        bool passkey = false;
        bool isEmpty() const;
    };

    /**
     * Add to an entry what only the others have, and move them to the recycle bin,
     * which must be enabled. The password of the entry that is kept never changes,
     * and its previous state goes to its history.
     */
    static Additions merge(Entry* keep, const QList<Entry*>& others, bool dryRun = false);

    /// Don't show these entries together again
    static void ignore(const QList<Entry*>& entries);
};

#endif // KEEPASSXL_DUPLICATEFINDER_H
