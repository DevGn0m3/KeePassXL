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

#ifndef KEEPASSXL_SITECHECKER_H
#define KEEPASSXL_SITECHECKER_H

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonDocument>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;

/// What was found out about a site, without logging in
struct SiteFacts
{
    QString host;
    QString domain;
    bool hostExists = false; ///< It has an address
    bool domainExists = false; ///< The domain has one, even if the host doesn't
    bool unregistered = false; ///< Nobody owns the domain, so anybody can buy it
    QDate registered; ///< When the current owner, or a previous one without interruption, got the domain
    int status = 0; ///< HTTP status, or 0 if it didn't answer
    bool badCertificate = false;
    QString redirectedTo; ///< Another domain
    bool parked = false; ///< For sale, or only with ads
};

struct SiteVerdict
{
    enum Status
    {
        Gone,
        Suspicious, ///< Don't type the password there
        Review,
        Working
    };
    enum Reason
    {
        NoReason = 0,
        Unregistered = 1,
        NoAddress = 2,
        HostMissing = 4, ///< The domain exists, but not this part of it
        NewOwner = 8, ///< Registered after the login was saved
        Parked = 16,
        BadCertificate = 32,
        Redirected = 64,
        NoAnswer = 128,
        NotFound = 256,
        ServerError = 512
    };
    Status status = Working;
    int reasons = NoReason;

    /// @param savedSince the oldest date known of the login
    static SiteVerdict of(const SiteFacts& facts, const QDateTime& savedSince);
};

/**
 * Looks up whether sites still exist and whose they are, slowly and one step at a time.
 *
 * Only the name of the site is sent: never the user, the password or the rest of the
 * address, and cookies are neither sent nor kept. The date of a domain is asked to the
 * registry in charge of it (RDAP), not to a third party.
 */
class SiteChecker : public QObject
{
    Q_OBJECT

public:
    explicit SiteChecker(QObject* parent = nullptr);
    ~SiteChecker() override;

    void start(const QStringList& hosts);
    void stop();
    bool isRunning() const;

    /// Hosts that can be checked: not local ones, addresses or special names
    static bool isPublic(const QString& host);

    // Parts of the work that don't need a network
    static QDate registrationDate(const QJsonDocument& rdap);
    static QString registryOf(const QJsonDocument& bootstrap, const QString& domain);
    static bool looksParked(const QUrl& url, const QByteArray& page);

signals:
    void checked(const SiteFacts& facts);
    void finished();
    /// There is no connection, so nothing can be said about any site
    void offline();

protected:
    struct Answer
    {
        int status = 0;
        bool badCertificate = false;
        QUrl url; ///< After the redirections
        QByteArray body;
        bool blocked = false; ///< By a redirection that was not followed
    };
    using LookupDone = std::function<void(bool exists)>;
    using FetchDone = std::function<void(const Answer&)>;

    // Replaced in the tests
    virtual void lookup(const QString& host, const LookupDone& done);
    virtual void fetch(const QUrl& url, qint64 maxSize, const FetchDone& done);

    /// Whoever has an old domain now must not be able to send requests to this network
    virtual bool mayFollow(const QUrl& from, const QUrl& to) const;

    int m_pause = 400; ///< Between one site and the next, in ms

private:
    void next();
    void check(const QString& host);
    void askSite(const SiteFacts& known, const QString& address, const QString& scheme);
    void askRegistry(const SiteFacts& facts);
    void done(const SiteFacts& facts);

    QNetworkAccessManager* const m_network;
    QTimer m_timer;
    QQueue<QString> m_hosts;
    int m_active = 0;
    /// Answers of a check that was stopped are ignored
    int m_run = 0;
    bool m_running = false;
    QJsonDocument m_bootstrap;
    QHash<QString, QPair<QDate, bool>> m_domains; ///< Several hosts may share one
};

#endif // KEEPASSXL_SITECHECKER_H
