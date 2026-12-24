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

#include "SavedLogin.h"

#include "DuplicateFinder.h"
#include "browser/BrowserAction.h"
#include "browser/BrowserMessageBuilder.h"
#include "browser/BrowserService.h"
#include "browser/BrowserSettings.h"
#include "core/CustomData.h"
#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "core/Metadata.h"

#include <QElapsedTimer>
#include <QQueue>
#include <QUrl>

#include <algorithm>

namespace
{
    // When each of the last misses happened
    QQueue<qint64>& misses()
    {
        static QQueue<qint64> times;
        return times;
    }

    // Setting the clock doesn't change it
    qint64 now()
    {
        static const auto timer = [] {
            QElapsedTimer started;
            started.start();
            return started;
        }();
        return timer.elapsed();
    }
} // namespace

SavedLogin SavedLogin::find(const Database* db,
                            const QStringList& keys,
                            const QString& url,
                            const QString& login,
                            const QString& password)
{
    const auto wanted = LoginSite::fromUrl(url);
    if (!db || !db->rootGroup() || wanted.key.isEmpty() || password.isEmpty()) {
        return {};
    }
    const auto user = LoginSite::normalizedUser(login);

    SavedLogin elsewhere;
    for (const auto* group : db->rootGroup()->groupsRecursive(true)) {
        // The same entries that the browser is allowed to know about
        const auto restrictKey = group->resolveCustomDataString(BrowserService::OPTION_RESTRICT_KEY);
        if (group->isRecycled() || group->resolveCustomDataTriState(BrowserService::OPTION_HIDE_ENTRY) == Group::Enable
            || (!restrictKey.isEmpty() && !keys.contains(restrictKey))) {
            continue;
        }
        for (auto* entry : group->entries()) {
            if (entry->customData()->contains(BrowserService::OPTION_HIDE_ENTRY)
                && entry->customData()->value(BrowserService::OPTION_HIDE_ENTRY) == TRUE_STR) {
                continue;
            }
            // The cheap comparisons first, so that few passwords are unmasked
            QList<LoginSite> sites;
            for (const auto& site : LoginSite::ofEntry(entry)) {
                if (site.domain == wanted.domain) {
                    sites << site;
                }
            }
            if (sites.isEmpty()) {
                continue;
            }
            const auto entryUser =
                LoginSite::normalizedUser(entry->resolveMultiplePlaceholders(entry->username()));
            if ((!user.isEmpty() && !entryUser.isEmpty() && user != entryUser)
                || entry->resolveMultiplePlaceholders(entry->password()) != password) {
                continue;
            }

            for (const auto& site : asConst(sites)) {
                // Like the browser does, an entry for site.com is also for login.site.com
                if (!site.isApp && (site.key == wanted.key || wanted.key.endsWith('.' + site.key))) {
                    return {Saved, entry, site.key};
                }
            }
            if (elsewhere.status == None) {
                elsewhere = {Elsewhere, entry, sites.first().isApp ? entry->title() : sites.first().key};
            }
        }
    }
    return elsewhere;
}

bool SavedLogin::mayAsk()
{
    auto& times = misses();
    while (!times.isEmpty() && now() - times.head() > 60 * 1000) {
        times.dequeue();
    }
    return times.size() < MaxMisses;
}

void SavedLogin::countMiss()
{
    misses().enqueue(now());
}

bool SavedLogin::canAddSite(const QString& url) const
{
    if (status != Elsewhere) {
        return false;
    }
    if (url.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return true;
    }
    // Otherwise, whoever controls the network could get the password from the insecure address
    const auto urls = entry->getAllUrls();
    return std::all_of(urls.cbegin(), urls.cend(), [](const QString& known) {
        return known.startsWith(QLatin1String("http://"), Qt::CaseInsensitive);
    });
}

void SavedLogin::addSite(const QString& url) const
{
    const QUrl full(url);
    const auto address = full.scheme() + QStringLiteral("://") + full.authority(QUrl::EncodeUnicode | QUrl::RemoveUserInfo);
    entry->beginUpdate();
    if (entry->url().isEmpty()) {
        entry->setUrl(address);
    } else {
        auto key = EntryAttributes::AdditionalUrlAttribute;
        for (int i = 1; entry->attributes()->hasKey(key); ++i) {
            key = QStringLiteral("%1_%2").arg(EntryAttributes::AdditionalUrlAttribute).arg(i);
        }
        entry->attributes()->set(key, address);
    }
    entry->endUpdate();
}

/**
 * KeePassXL's part of BrowserAction, for "kpxl-check-login" and "kpxl-add-site".
 *
 * Both need the user and the password, so they tell nothing to who doesn't already
 * know them, and an address can only be added within the same domain.
 */
QJsonObject BrowserAction::handleSavedLogin(const QJsonObject& json, const QString& action)
{
    if (!m_associated) {
        return getErrorReply(action, ERROR_KEEPASS_ASSOCIATION_FAILED);
    }
    const auto request = decodeRequest(json);
    if (request.isEmpty()) {
        return getErrorReply(action, ERROR_KEEPASS_CANNOT_DECRYPT_MESSAGE);
    }
    const auto url = request.getString("url");
    const QUrl parsed(url);
    if (parsed.host().isEmpty()
        || (parsed.scheme() != QLatin1String("https") && parsed.scheme() != QLatin1String("http"))) {
        return getErrorReply(action, ERROR_KEEPASS_NO_URL_PROVIDED);
    }

    if (!SavedLogin::mayAsk()) {
        qWarning("Too many logins that aren't stored were asked for. Waiting before answering again.");
        return buildResponse(action, request.incrementedNonce, {{"status", QStringLiteral("none")}});
    }

    const auto connections = getConnectionKeys(request);
    auto databases = browserSettings()->searchInAllDatabases()
                         ? browserService()->getOpenDatabases()
                         : QList<QSharedPointer<Database>>{browserService()->getDatabase()};
    SavedLogin found;
    for (const auto& db : asConst(databases)) {
        if (!db) {
            continue;
        }
        // Only the databases connected to this browser
        QStringList keys;
        for (const auto& connection : connections) {
            const auto key = db->metadata()->customData()->value(
                CustomData::getKeyWithPrefix(CustomData::BrowserKeyPrefix, connection.first));
            if (!key.isEmpty() && key == connection.second) {
                keys << connection.first;
            }
        }
        if (keys.isEmpty()) {
            continue;
        }
        const auto result =
            SavedLogin::find(db.data(), keys, url, request.getString("login"), request.getString("password"));
        if (result.status == SavedLogin::Saved) {
            found = result;
            break;
        }
        if (found.status == SavedLogin::None) {
            found = result;
        }
    }

    if (found.status == SavedLogin::None) {
        SavedLogin::countMiss();
    } else if (found.status == SavedLogin::Elsewhere && !found.canAddSite(url)) {
        found = {};
    }

    if (action == QLatin1String("kpxl-add-site") && found.status == SavedLogin::Elsewhere) {
        found.addSite(url);
        found.status = SavedLogin::Saved;
    }

    static const char* const names[] = {"none", "saved", "elsewhere"};
    Parameters params{{"status", QString::fromLatin1(names[found.status])}};
    if (found.status == SavedLogin::Elsewhere) {
        params["site"] = found.site;
    }
    return buildResponse(action, request.incrementedNonce, params);
}
