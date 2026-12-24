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

#include "DuplicateFinder.h"

#include "core/AutoTypeAssociations.h"
#include "core/CustomData.h"
#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "core/Totp.h"
#include "gui/UrlTools.h"
#include "keeshare/KeeShare.h"

#include <QCryptographicHash>
#include <QHash>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QUrl>

#include <algorithm>
#include <functional>
#include <numeric>

namespace
{
    const QString IgnoreKey = QStringLiteral("KPXL_NotDuplicate");
    const QChar Separator('\n');

    QString baseDomain(const QString& host)
    {
#if defined(KPXC_FEATURE_NETWORK) || defined(KPXC_FEATURE_BROWSER)
        // Looks up the public suffix list, which is slow for thousands of entries
        static QHash<QString, QString> cache;
        auto found = cache.constFind(host);
        if (found == cache.constEnd()) {
            found = cache.insert(host, UrlTools::getBaseDomainFromUrl(QStringLiteral("https://") + host));
        }
        return *found;
#else
        return host;
#endif
    }

    bool isLocalHost(const QString& host)
    {
#if defined(KPXC_FEATURE_NETWORK) || defined(KPXC_FEATURE_BROWSER)
        if (UrlTools::isIpAddress(host)) {
            return true;
        }
#endif
        return !host.contains('.') || host.endsWith(QLatin1String(".local")) || host.endsWith(QLatin1String(".lan"));
    }

    QString resolvedPassword(const Entry* entry)
    {
        return entry->resolveMultiplePlaceholders(entry->password());
    }

    QString resolvedUser(const Entry* entry)
    {
        return entry->resolveMultiplePlaceholders(entry->username()).trimmed();
    }

    QString resolvedTitle(const Entry* entry)
    {
        return entry->resolveMultiplePlaceholders(entry->title()).trimmed();
    }

    // Names that browsers make up from the address or the user say nothing new
    bool isMeaningfulTitle(const Entry* entry)
    {
        auto title = resolvedTitle(entry).toLower();
        if (title.contains(QLatin1String("://"))) {
            return false;
        }
        QStringList known{resolvedUser(entry).toLower(), QStringLiteral("www.")};
        for (const auto& site : LoginSite::ofEntry(entry)) {
            if (title == site.domain.section('.', 0, 0)) {
                return false;
            }
            known << site.key.section(':', -1) << site.key << site.domain;
        }
        // The longest first, because some contain others
        std::sort(known.begin(), known.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
        for (const auto& text : asConst(known)) {
            if (!text.isEmpty()) {
                title.remove(text);
            }
        }
        return std::any_of(title.cbegin(), title.cend(), [](QChar c) { return c.isLetterOrNumber(); });
    }

    QString totpId(const Entry* entry)
    {
        const auto totp = entry->totpSettings();
        if (!totp) {
            return {};
        }
        return QStringLiteral("%1/%2/%3/%4")
            .arg(QString(totp->key).remove(' ').remove('=').toUpper())
            .arg(totp->digits)
            .arg(totp->step)
            .arg(static_cast<int>(totp->algorithm));
    }

    QString passkeyId(const Entry* entry)
    {
        return entry->attributes()->value(EntryAttributes::KPEX_PASSKEY_CREDENTIAL_ID);
    }

    bool isHandledApart(const QString& key)
    {
        return key.startsWith(EntryAttributes::AdditionalUrlAttribute) || EntryAttributes::isPasskeyAttribute(key)
               || key == Totp::ATTRIBUTE_OTP || key == Totp::ATTRIBUTE_SEED || key == Totp::ATTRIBUTE_SETTINGS;
    }

    QStringList ownAttributes(const Entry* entry)
    {
        QStringList keys;
        for (const auto& key : entry->attributes()->customKeys()) {
            if (!isHandledApart(key)) {
                keys << key;
            }
        }
        return keys;
    }

    bool isInSharedFolder(const Entry* entry)
    {
        for (auto* group = entry->group(); group; group = group->parentGroup()) {
            if (KeeShare::isShared(group)) {
                return true;
            }
        }
        return false;
    }

    QSet<QString> siteKeys(const Entry* entry)
    {
        QSet<QString> keys;
        for (const auto& site : LoginSite::ofEntry(entry)) {
            keys << site.key;
        }
        return keys;
    }

    int differencesOf(const QList<Entry*>& entries)
    {
        int differences = 0;
        QSet<QString> users, titles, notes, totps, passkeys, passwords;
        QHash<QString, QByteArray> attachments;
        QHash<QString, QString> attributes;
        QStringList sequences;
        const auto sites = siteKeys(entries.first());

        for (const auto* entry : entries) {
            if (siteKeys(entry) != sites) {
                differences |= DuplicateGroup::Sites;
            }
            for (const auto& site : LoginSite::ofEntry(entry)) {
                if (site.isApp && !sites.contains(site.key)) {
                    differences |= DuplicateGroup::Apps;
                }
            }
            // The case matters in some places, but not in email addresses
            const auto user = resolvedUser(entry);
            users << (user.contains('@') ? user.toLower() : user);
            passwords << resolvedPassword(entry);
            if (isMeaningfulTitle(entry)) {
                titles << resolvedTitle(entry).toLower();
            }
            if (const auto text = entry->notes().trimmed(); !text.isEmpty()) {
                notes << text;
            }
            if (const auto id = totpId(entry); !id.isEmpty()) {
                totps << id;
            }
            if (const auto id = passkeyId(entry); !id.isEmpty()) {
                passkeys << id;
            }
            for (const auto& name : entry->attachments()->keys()) {
                const auto value = entry->attachments()->value(name);
                if (attachments.value(name, value) != value) {
                    differences |= DuplicateGroup::Attachments;
                }
                attachments[name] = value;
            }
            for (const auto& name : ownAttributes(entry)) {
                const auto value = entry->attributes()->value(name);
                if (attributes.contains(name) && attributes[name] != value) {
                    differences |= DuplicateGroup::Attributes;
                }
                attributes[name] = value;
            }
            if (!entry->defaultAutoTypeSequence().isEmpty()
                && !sequences.contains(entry->defaultAutoTypeSequence())) {
                sequences << entry->defaultAutoTypeSequence();
            }
            if (entry->autoTypeEnabled() != entries.first()->autoTypeEnabled()) {
                differences |= DuplicateGroup::AutoType;
            }
            if (entry->timeInfo().expires() != entries.first()->timeInfo().expires()
                || (entry->timeInfo().expires()
                    && entry->timeInfo().expiryTime() != entries.first()->timeInfo().expiryTime())) {
                differences |= DuplicateGroup::Expiry;
            }
        }

        differences |= users.size() > 1 ? DuplicateGroup::Users : 0;
        differences |= titles.size() > 1 ? DuplicateGroup::Titles : 0;
        differences |= notes.size() > 1 ? DuplicateGroup::Notes : 0;
        differences |= sequences.size() > 1 ? DuplicateGroup::AutoType : 0;
        differences |= passwords.size() > 1 ? DuplicateGroup::Passwords : 0;
        differences |= totps.size() > 1 ? DuplicateGroup::Totps : 0;
        differences |= passkeys.size() > 1 ? DuplicateGroup::Passkeys : 0;
        return differences;
    }

    // Which one has the most to lose if it was the one to go
    int weight(const Entry* entry)
    {
        const bool isReference = entry->isAttributeReference(EntryAttributes::PasswordKey)
                                 || entry->isAttributeReference(EntryAttributes::UserNameKey);
        return (isReference ? -1000 : 0) + (passkeyId(entry).isEmpty() ? 0 : 200) + (entry->hasTotp() ? 100 : 0)
               + (entry->attachments()->isEmpty() ? 0 : 40) + (ownAttributes(entry).isEmpty() ? 0 : 20)
               + (entry->notes().trimmed().isEmpty() ? 0 : 20) + (isMeaningfulTitle(entry) ? 10 : 0)
               + (resolvedUser(entry).isEmpty() ? 0 : 10) + (LoginSite::fromUrl(entry->url()).isApp ? 0 : 5)
               + (entry->url().isEmpty() ? 0 : 5) + (entry->historyItems().isEmpty() ? 0 : 2)
               + (entry->title().contains(QLatin1String("://")) ? 0 : 1);
    }

    void sortByWeight(QList<Entry*>& entries)
    {
        QHash<const Entry*, int> weights;
        for (const auto* entry : entries) {
            weights[entry] = weight(entry);
        }
        std::stable_sort(entries.begin(), entries.end(), [&](const Entry* a, const Entry* b) {
            if (weights[a] != weights[b]) {
                return weights[a] > weights[b];
            }
            // Then the one that was there first, rather than the one just imported
            return a->timeInfo().creationTime() < b->timeInfo().creationTime();
        });
    }

    // For conflicts, the most recent password is the one that most likely works
    void sortByDate(QList<Entry*>& entries)
    {
        std::stable_sort(entries.begin(), entries.end(), [](const Entry* a, const Entry* b) {
            return a->timeInfo().lastModificationTime() > b->timeInfo().lastModificationTime();
        });
    }

    bool isIgnored(const QList<Entry*>& entries)
    {
        QSet<QString> marks;
        for (const auto* entry : entries) {
            marks << (entry->customData()->contains(IgnoreKey) ? entry->customData()->value(IgnoreKey) : QString());
        }
        return marks.size() == 1 && !marks.contains(QString());
    }

    // Disjoint sets of entries
    class Clusters
    {
    public:
        explicit Clusters(int size)
            : m_parents(size)
        {
            std::iota(m_parents.begin(), m_parents.end(), 0);
        }
        int find(int item)
        {
            while (m_parents[item] != item) {
                item = m_parents[item] = m_parents[m_parents[item]];
            }
            return item;
        }
        void join(int a, int b)
        {
            // The first one stays as the root, so that the result keeps the order
            const auto first = std::min(find(a), find(b));
            const auto second = std::max(find(a), find(b));
            m_parents[second] = first;
        }

    private:
        QList<int> m_parents;
    };

    // Point references at another entry with the same login
    void retarget(Entry* entry, const Entry* from, const Entry* to)
    {
        entry->beginUpdate();
        for (const auto& key : entry->attributes()->keys()) {
            auto value = entry->attributes()->value(key);
            if (value.contains(QLatin1String("{REF:"), Qt::CaseInsensitive)
                && value.contains(from->uuidToHex(), Qt::CaseInsensitive)) {
                value.replace(from->uuidToHex(), to->uuidToHex(), Qt::CaseInsensitive);
                entry->attributes()->set(key, value, entry->attributes()->isProtected(key));
            }
        }
        entry->endUpdate();
    }

    QString freeName(const QString& name, const std::function<bool(QString)>& isUsed)
    {
        const auto dot = name.lastIndexOf('.');
        const auto stem = dot > 0 ? name.left(dot) : name;
        const auto extension = dot > 0 ? name.mid(dot) : QString();
        auto candidate = name;
        for (int i = 2; isUsed(candidate); ++i) {
            candidate = QStringLiteral("%1 (%2)%3").arg(stem).arg(i).arg(extension);
        }
        return candidate;
    }
} // namespace

LoginSite LoginSite::fromUrl(const QString& text)
{
    auto url = text.trimmed();
    if (url.size() > 1 && url.startsWith('"') && url.endsWith('"')) {
        url = url.mid(1, url.size() - 2); // KeePassXC's syntax for "only this exact address"
    }
    if (url.isEmpty()) {
        return {};
    }

    LoginSite site;
    // Chrome: android://<signature>@com.site.app/  Others: androidapp://com.site.app
    if (url.startsWith(QLatin1String("android"), Qt::CaseInsensitive) && url.contains(QLatin1String("://"))) {
        auto package = url.section(QStringLiteral("://"), 1).section('/', 0, 0).section('@', -1).toLower();
        auto labels = package.split('.', Qt::SkipEmptyParts);
        std::reverse(labels.begin(), labels.end());
        site.isApp = true;
        site.key = QStringLiteral("android:") + package;
        site.domain = labels.size() > 1 ? baseDomain(labels.join('.')) : package;
        return site;
    }

    const auto wildcard = QStringLiteral("kpxl-any");
    url.replace('*', wildcard);
    const auto parsed = url.contains(QLatin1String("://")) ? QUrl(url) : QUrl(QStringLiteral("https://") + url);
    const auto scheme = parsed.scheme().toLower();
    auto host = parsed.host().toLower();
    if (host.isEmpty() || scheme == QLatin1String("cmd") || scheme == QLatin1String("kdbx")) {
        site.key = site.domain = text.trimmed();
        return site;
    }
    if (host.endsWith('.')) {
        host.chop(1);
    }

    const bool isWeb = scheme == QLatin1String("http") || scheme == QLatin1String("https");
    QString service;
    if (!isWeb) {
        service = scheme + QStringLiteral("://");
    }
    const auto port = parsed.port();
    const bool usualPort = port == -1 || (isWeb && (port == 80 || port == 443));

    if (isLocalHost(host)) {
        // At home or at work, each port or path is often another program
        auto path = parsed.path();
        while (path.endsWith('/')) {
            path.chop(1);
        }
        site.domain = service + host + (usualPort ? QString() : QStringLiteral(":%1").arg(port));
        site.key = site.domain + path;
        return site;
    }

    site.domain = service + baseDomain(host);
    if (host.startsWith(QLatin1String("www.")) && host.count('.') > 1) {
        host.remove(0, 4);
    }
    site.key = service + host + (usualPort ? QString() : QStringLiteral(":%1").arg(port));
    site.key.replace(wildcard, QStringLiteral("*"));
    return site;
}

QList<LoginSite> LoginSite::ofEntry(const Entry* entry)
{
    QList<LoginSite> sites;
    QSet<QString> seen;
    for (const auto& url : entry->getAllUrls()) {
        const auto site = fromUrl(entry->resolveMultiplePlaceholders(url));
        if (!site.key.isEmpty() && !seen.contains(site.key)) {
            seen << site.key;
            sites << site;
        }
    }
    return sites;
}

QString LoginSite::normalizedUser(const QString& username)
{
    return username.trimmed().toCaseFolded();
}

bool DuplicateFinder::Additions::isEmpty() const
{
    return urls.isEmpty() && titles.isEmpty() && attachments.isEmpty() && attributes.isEmpty() && tags.isEmpty()
           && !username && !notes && !totp && !passkey;
}

QList<DuplicateGroup> DuplicateFinder::find(const Group* root)
{
    QList<Entry*> entries;
    if (!root) {
        return {};
    }

    struct Login
    {
        QString user;
        QByteArray password;
        QStringList domains;
        QSet<QString> sites;
    };
    QList<Login> logins;

    // Passwords are compared by a keyed hash so that no list with all of them exists
    QByteArray salt(32, Qt::Uninitialized);
    QRandomGenerator::system()->generate(salt.begin(), salt.end());

    for (auto* entry : root->entriesRecursive()) {
        if (entry->isRecycled() || isInSharedFolder(entry)) {
            continue;
        }
        const auto password = resolvedPassword(entry);
        if (password.isEmpty()) {
            continue;
        }

        Login login;
        login.user = LoginSite::normalizedUser(resolvedUser(entry));
        login.password = QMessageAuthenticationCode::hash(password.toUtf8(), salt, QCryptographicHash::Sha256);
        for (const auto& site : LoginSite::ofEntry(entry)) {
            login.domains << site.domain;
            login.sites << site.key;
        }
        if (login.domains.isEmpty()) {
            // Without an address, only the name tells what it is for
            const auto title = resolvedTitle(entry).toLower();
            if (title.isEmpty()) {
                continue;
            }
            login.domains << Separator + title;
            login.sites << Separator + title;
        }
        entries << entry;
        logins << login;
    }

    // Same domain, user and password
    Clusters clusters(entries.size());
    QHash<QString, int> byLogin;
    QHash<QString, QList<int>> byPassword; // for those without a user
    for (int i = 0; i < entries.size(); ++i) {
        for (const auto& domain : logins[i].domains) {
            const auto place = domain + Separator + QString::fromLatin1(logins[i].password.toHex());
            const auto key = place + Separator + logins[i].user;
            if (byLogin.contains(key)) {
                clusters.join(byLogin[key], i);
            } else {
                byLogin[key] = i;
            }
            byPassword[place] << i;
        }
    }
    // An entry without a user is the same login if only one user has that password there
    for (const auto& items : asConst(byPassword)) {
        QSet<QString> users;
        int withUser = -1;
        for (const auto i : items) {
            if (!logins[i].user.isEmpty()) {
                users << logins[i].user;
                withUser = i;
            }
        }
        if (users.size() == 1) {
            for (const auto i : items) {
                if (logins[i].user.isEmpty()) {
                    clusters.join(withUser, i);
                }
            }
        }
    }

    QHash<int, QList<Entry*>> members;
    QList<int> roots;
    for (int i = 0; i < entries.size(); ++i) {
        const auto cluster = clusters.find(i);
        if (!members.contains(cluster)) {
            roots << cluster;
        }
        members[cluster] << entries[i];
    }

    QList<DuplicateGroup> identical, mergeable, conflicts;
    QHash<int, Entry*> best;
    for (const auto cluster : roots) {
        auto& items = members[cluster];
        sortByWeight(items);
        best[cluster] = items.first();
        if (items.size() < 2 || isIgnored(items)) {
            continue;
        }
        DuplicateGroup group;
        group.entries = items;
        group.differences = differencesOf(items);
        if (group.differences & (DuplicateGroup::Totps | DuplicateGroup::Passkeys)) {
            group.kind = DuplicateGroup::Conflict;
            sortByDate(group.entries);
            conflicts << group;
        } else if (group.differences) {
            group.kind = DuplicateGroup::Mergeable;
            mergeable << group;
        } else {
            identical << group;
        }
    }

    // Same exact site and user, but another password
    Clusters rivals(entries.size());
    QHash<QString, int> bySite;
    for (int i = 0; i < entries.size(); ++i) {
        if (logins[i].user.isEmpty()) {
            continue;
        }
        const auto cluster = clusters.find(i);
        for (const auto& site : asConst(logins[i].sites)) {
            const auto key = site + Separator + logins[i].user;
            if (bySite.contains(key)) {
                rivals.join(bySite[key], cluster);
            } else {
                bySite[key] = cluster;
            }
        }
    }
    QHash<int, QList<Entry*>> rivalries;
    QList<int> rivalRoots;
    for (const auto cluster : roots) {
        const auto rivalry = rivals.find(cluster);
        if (!rivalries.contains(rivalry)) {
            rivalRoots << rivalry;
        }
        // One of each password. The copies are shown in their own group.
        rivalries[rivalry] << best[cluster];
    }
    for (const auto rivalry : rivalRoots) {
        auto items = rivalries[rivalry];
        if (items.size() < 2 || isIgnored(items)) {
            continue;
        }
        sortByDate(items);
        conflicts << DuplicateGroup{DuplicateGroup::Conflict, differencesOf(items), items};
    }

    return identical + mergeable + conflicts;
}

DuplicateFinder::Additions DuplicateFinder::merge(Entry* keep, const QList<Entry*>& others, bool dryRun)
{
    Additions added;
    auto* db = keep->database();
    // Without it, recycleEntry() would delete them for good
    if (!dryRun && (!db || !db->metadata()->recycleBinEnabled())) {
        return added;
    }

    auto sites = siteKeys(keep);
    auto titles = QSet<QString>{resolvedTitle(keep).toLower()};
    auto notes = keep->notes();
    auto url = keep->url();
    auto created = keep->timeInfo().creationTime();
    const auto password = resolvedPassword(keep);

    if (!dryRun) {
        keep->beginUpdate();
        for (const auto* other : others) {
            keep->replaceReferencesWithValues(other);
        }
    }

    for (auto* other : others) {
        if (resolvedUser(keep).isEmpty() && !resolvedUser(other).isEmpty() && !added.username) {
            added.username = true;
            if (!dryRun) {
                keep->setUsername(resolvedUser(other));
            }
        }

        // Addresses, unless the one kept already covers them
        for (const auto& text : other->getAllUrls()) {
            const auto site = LoginSite::fromUrl(other->resolveMultiplePlaceholders(text));
            if (site.key.isEmpty() || sites.contains(site.key)) {
                continue;
            }
            sites << site.key;
            added.urls << text;
            if (url.isEmpty()) {
                url = text;
                if (!dryRun) {
                    keep->setUrl(text);
                }
            } else if (!dryRun) {
                auto key = EntryAttributes::AdditionalUrlAttribute;
                for (int i = 1; keep->attributes()->hasKey(key); ++i) {
                    key = QStringLiteral("%1_%2").arg(EntryAttributes::AdditionalUrlAttribute).arg(i);
                }
                keep->attributes()->set(key, text);
            }
        }

        const auto title = resolvedTitle(other);
        if (isMeaningfulTitle(other) && !titles.contains(title.toLower())) {
            titles << title.toLower();
            added.titles << title;
        }

        const auto otherNotes = other->notes().trimmed();
        if (!otherNotes.isEmpty() && !notes.contains(otherNotes)) {
            notes = notes.trimmed().isEmpty() ? otherNotes : notes + QStringLiteral("\n\n") + otherNotes;
            added.notes = true;
        }

        if (other->hasTotp() && !keep->hasTotp() && !added.totp) {
            added.totp = true;
            if (!dryRun) {
                // Not setTotp(), which makes its own history item
                for (const auto& key : {Totp::ATTRIBUTE_OTP, Totp::ATTRIBUTE_SEED, Totp::ATTRIBUTE_SETTINGS}) {
                    if (other->attributes()->hasKey(key)) {
                        keep->attributes()->set(
                            key, other->attributes()->value(key), other->attributes()->isProtected(key));
                    }
                }
            }
        }

        if (!passkeyId(other).isEmpty() && passkeyId(keep).isEmpty() && !added.passkey) {
            added.passkey = true;
            if (!dryRun) {
                for (const auto& key : other->attributes()->keys()) {
                    if (EntryAttributes::isPasskeyAttribute(key)) {
                        keep->attributes()->set(
                            key, other->attributes()->value(key), other->attributes()->isProtected(key));
                    }
                }
            }
        }

        for (const auto& name : ownAttributes(other)) {
            const auto value = other->attributes()->value(name);
            if (keep->attributes()->hasKey(name) && keep->attributes()->value(name) == value) {
                continue;
            }
            const auto free = freeName(name, [&](const QString& candidate) {
                return keep->attributes()->hasKey(candidate) || added.attributes.contains(candidate);
            });
            added.attributes << free;
            if (!dryRun) {
                keep->attributes()->set(free, value, other->attributes()->isProtected(name));
            }
        }

        for (const auto& name : other->attachments()->keys()) {
            const auto value = other->attachments()->value(name);
            if (keep->attachments()->values().contains(value)) {
                continue;
            }
            const auto free = freeName(name, [&](const QString& candidate) {
                return keep->attachments()->hasKey(candidate) || added.attachments.contains(candidate);
            });
            added.attachments << free;
            if (!dryRun) {
                keep->attachments()->set(free, value);
            }
        }

        for (const auto& tag : other->tagList()) {
            if (!keep->tagList().contains(tag) && !added.tags.contains(tag)) {
                added.tags << tag;
                if (!dryRun) {
                    keep->addTag(tag);
                }
            }
        }

        if (dryRun) {
            continue;
        }

        const auto existing = keep->autoTypeAssociations()->getAll();
        for (const auto& association : other->autoTypeAssociations()->getAll()) {
            if (!existing.contains(association)) {
                keep->autoTypeAssociations()->add(association);
            }
        }
        if (keep->defaultAutoTypeSequence().isEmpty()) {
            keep->setDefaultAutoTypeSequence(other->defaultAutoTypeSequence());
        }
        if (!keep->timeInfo().expires() && other->timeInfo().expires()) {
            keep->setExpires(true);
            keep->setExpiryTime(other->timeInfo().expiryTime());
        }
        if (keep->iconUuid().isNull() && keep->iconNumber() == Entry::DefaultIconNumber) {
            if (!other->iconUuid().isNull()) {
                keep->setIcon(other->iconUuid());
            } else if (other->iconNumber() != Entry::DefaultIconNumber) {
                keep->setIcon(other->iconNumber());
            }
        }
        // For example, the browser's permissions
        for (const auto& key : other->customData()->keys()) {
            if (!keep->customData()->contains(key) && key != CustomData::LastModified && key != IgnoreKey) {
                keep->customData()->set(key, other->customData()->value(key));
            }
        }
        created = std::min(created, other->timeInfo().creationTime());
    }

    if (dryRun) {
        return added;
    }

    if (!added.titles.isEmpty()) {
        notes = (notes.trimmed().isEmpty() ? QString() : notes + QStringLiteral("\n\n"))
                + QObject::tr("Also saved as: %1").arg(added.titles.join(QStringLiteral(", ")));
    }
    if (notes != keep->notes()) {
        keep->setNotes(notes);
    }
    keep->endUpdate();
    auto times = keep->timeInfo();
    times.setCreationTime(created);
    keep->setTimeInfo(times);

    for (auto* other : others) {
        const bool sameLogin = resolvedPassword(other) == password
                               && LoginSite::normalizedUser(resolvedUser(other))
                                      == LoginSite::normalizedUser(resolvedUser(keep));
        for (auto* reference : db->rootGroup()->referencesRecursive(other)) {
            if (reference == keep || others.contains(reference)) {
                continue;
            }
            if (sameLogin) {
                retarget(reference, other, keep);
            } else {
                reference->beginUpdate();
                reference->replaceReferencesWithValues(other);
                reference->endUpdate();
            }
        }
        db->recycleEntry(other);
    }
    return added;
}

void DuplicateFinder::ignore(const QList<Entry*>& entries)
{
    // The same mark in all of them, so that a new copy shows them again
    const auto mark = QString::number(QRandomGenerator::system()->generate64(), 16);
    for (auto* entry : entries) {
        entry->customData()->set(IgnoreKey, mark);
    }
}
