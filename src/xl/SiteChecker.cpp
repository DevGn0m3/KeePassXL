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

#include "SiteChecker.h"

#include "core/Global.h"
#include "gui/UrlTools.h"

#include <QHostInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkCookieJar>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSslError>

namespace
{
    constexpr int MaxActive = 3;
    constexpr int Timeout = 15000;
    constexpr qint64 MaxPage = 64 * 1024;
    constexpr qint64 MaxRegistry = 1024 * 1024;

    // IANA's list of the registry in charge of each ending, such as .com or .ar
    const QString BootstrapUrl = QStringLiteral("https://data.iana.org/rdap/dns.json");

    QString domainOf(const QString& host)
    {
        return UrlTools::getBaseDomainFromUrl(QStringLiteral("https://") + host);
    }
} // namespace

SiteVerdict SiteVerdict::of(const SiteFacts& facts, const QDateTime& savedSince)
{
    SiteVerdict verdict;
    if (!facts.hostExists) {
        if (facts.domainExists) {
            verdict.reasons = HostMissing;
            verdict.status = Review;
        } else {
            verdict.reasons = facts.unregistered ? Unregistered : NoAddress;
            verdict.status = Gone;
        }
    } else if (facts.parked) {
        verdict.reasons = Parked;
        verdict.status = Suspicious;
    } else {
        verdict.reasons |= facts.badCertificate ? BadCertificate : NoReason;
        verdict.reasons |= !facts.redirectedTo.isEmpty() ? Redirected : NoReason;
        verdict.reasons |= !facts.status && !facts.badCertificate ? NoAnswer : NoReason;
        // Other errors, like "forbidden", are how sites answer to programs
        verdict.reasons |= facts.status == 404 || facts.status == 410 ? NotFound : NoReason;
        verdict.reasons |= facts.status >= 500 && facts.status != 503 ? ServerError : NoReason;
        verdict.status = verdict.reasons ? Review : Working;
    }
    // A day of margin for time zones
    if (facts.registered.isValid() && savedSince.isValid()
        && facts.registered > savedSince.toUTC().date().addDays(1)) {
        verdict.reasons |= NewOwner;
        if (verdict.status != Gone) {
            verdict.status = Suspicious;
        }
    }
    return verdict;
}

SiteChecker::SiteChecker(QObject* parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &SiteChecker::next);
}

SiteChecker::~SiteChecker()
{
    stop();
}

bool SiteChecker::isPublic(const QString& host)
{
    static const QStringList reserved = {
        "localhost", "local", "lan", "home", "internal", "intranet", "test", "example", "invalid", "onion", "corp"};
    return host.contains('.') && !host.contains('*') && !UrlTools::isIpAddress(host)
           && !reserved.contains(host.section('.', -1).toLower())
           && !host.endsWith(QLatin1String("home.arpa"), Qt::CaseInsensitive)
           && !UrlTools::domainHasIllegalCharacters(host);
}

QDate SiteChecker::registrationDate(const QJsonDocument& rdap)
{
    const auto events = rdap.object().value("events").toArray();
    for (const auto& event : events) {
        const auto object = event.toObject();
        if (object.value("eventAction").toString() == QLatin1String("registration")) {
            return QDate::fromString(object.value("eventDate").toString().left(10), Qt::ISODate);
        }
    }
    return {};
}

QString SiteChecker::registryOf(const QJsonDocument& bootstrap, const QString& domain)
{
    const auto ending = domain.section('.', -1).toLower();
    const auto services = bootstrap.object().value("services").toArray();
    for (const auto& service : services) {
        if (service.toArray().at(0).toArray().contains(ending)) {
            const auto urls = service.toArray().at(1).toArray();
            for (const auto& url : urls) {
                if (url.toString().startsWith(QLatin1String("https://"))) {
                    return url.toString() + (url.toString().endsWith('/') ? "" : "/");
                }
            }
        }
    }
    return {};
}

bool SiteChecker::looksParked(const QUrl& url, const QByteArray& page)
{
    static const QStringList sellers = {"hugedomains.com",
                                        "dan.com",
                                        "sedo.com",
                                        "sedoparking.com",
                                        "afternic.com",
                                        "bodis.com",
                                        "parkingcrew.net",
                                        "above.com",
                                        "undeveloped.com",
                                        "domainmarket.com",
                                        "buydomains.com",
                                        "namebright.com"};
    static const QList<QByteArray> phrases = {"domain is for sale",
                                              "domain may be for sale",
                                              "domain name is for sale",
                                              "buy this domain",
                                              "this domain has expired",
                                              "this domain is parked",
                                              "dominio en venta",
                                              "dominio est\xc3\xa1 en venta",
                                              "dominio ha expirado",
                                              "sedoparking.com",
                                              "parkingcrew.net",
                                              "/lander\""};
    if (sellers.contains(domainOf(url.host()))) {
        return true;
    }
    const auto text = page.toLower();
    return std::any_of(phrases.cbegin(), phrases.cend(), [&](const auto& phrase) { return text.contains(phrase); });
}

void SiteChecker::start(const QStringList& hosts)
{
    stop();
    m_running = true;
    for (const auto& host : hosts) {
        if (isPublic(host)) {
            m_hosts.enqueue(host);
        }
    }

    // It also tells whether there is a connection at all
    const auto run = m_run;
    fetch(QUrl(BootstrapUrl), MaxRegistry, [this, run](const Answer& answer) {
        if (run != m_run) {
            return;
        }
        if (answer.status == 0) {
            stop();
            emit offline();
            return;
        }
        m_bootstrap = QJsonDocument::fromJson(answer.body);
        next();
    });
}

void SiteChecker::stop()
{
    ++m_run;
    m_running = false;
    m_active = 0;
    m_timer.stop();
    m_hosts.clear();
    const auto replies = m_network->findChildren<QNetworkReply*>();
    for (auto* reply : replies) {
        reply->abort();
    }
}

bool SiteChecker::isRunning() const
{
    return m_running;
}

void SiteChecker::next()
{
    if (!m_running) {
        return;
    }
    if (m_hosts.isEmpty()) {
        if (m_active == 0) {
            m_running = false;
            emit finished();
        }
        return;
    }
    if (m_active < MaxActive) {
        ++m_active;
        check(m_hosts.dequeue());
        m_timer.start(m_pause);
    }
}

void SiteChecker::check(const QString& host)
{
    SiteFacts facts;
    facts.host = host;
    facts.domain = domainOf(host);
    const auto run = m_run;
    lookup(host, [this, run, facts](bool exists) mutable {
        if (run != m_run) {
            return;
        }
        facts.hostExists = exists;
        facts.domainExists = exists;
        if (exists) {
            askSite(facts, facts.host, QStringLiteral("https"));
        } else {
            // Many domains only have an address with "www"
            const auto other = facts.host == facts.domain ? "www." + facts.domain : facts.domain;
            lookup(other, [this, run, facts, other](bool otherExists) mutable {
                if (run != m_run) {
                    return;
                }
                facts.domainExists = otherExists;
                if (otherExists && facts.host == facts.domain) {
                    facts.hostExists = true;
                    askSite(facts, other, QStringLiteral("https"));
                } else {
                    askRegistry(facts);
                }
            });
        }
    });
}

void SiteChecker::askSite(const SiteFacts& known, const QString& address, const QString& scheme)
{
    QUrl url;
    url.setScheme(scheme);
    url.setHost(address);
    url.setPath("/");
    const auto run = m_run;
    fetch(url, MaxPage, [this, run, known, address, scheme](const Answer& answer) {
        if (run != m_run) {
            return;
        }
        if (answer.status == 0 && !answer.badCertificate && scheme == QLatin1String("https")) {
            askSite(known, address, QStringLiteral("http"));
            return;
        }
        auto facts = known;
        facts.status = answer.status;
        facts.badCertificate = answer.badCertificate;
        if (answer.status) {
            facts.parked = looksParked(answer.url, answer.body);
            const auto domain = domainOf(answer.url.host());
            if (domain != facts.domain) {
                facts.redirectedTo = domain;
            }
        }
        askRegistry(facts);
    });
}

void SiteChecker::askRegistry(const SiteFacts& facts)
{
    const auto finish = [this](SiteFacts result, const QPair<QDate, bool>& domain) {
        result.registered = domain.first;
        // Some addresses, like user.github.io, aren't registered as such
        result.unregistered = domain.second && !result.hostExists && !result.domainExists;
        done(result);
    };

    if (m_domains.contains(facts.domain)) {
        finish(facts, m_domains.value(facts.domain));
        return;
    }
    const auto registry = registryOf(m_bootstrap, facts.domain);
    if (registry.isEmpty()) {
        finish(facts, {});
        return;
    }
    const auto run = m_run;
    fetch(QUrl(registry + "domain/" + QString::fromLatin1(QUrl::toAce(facts.domain))),
          MaxRegistry,
          [this, run, facts, finish](const Answer& answer) {
              if (run != m_run) {
                  return;
              }
              QPair<QDate, bool> domain;
              if (answer.status == 200) {
                  domain.first = registrationDate(QJsonDocument::fromJson(answer.body));
              }
              domain.second = answer.status == 404;
              if (answer.status == 200 || answer.status == 404) {
                  m_domains[facts.domain] = domain;
              }
              finish(facts, domain);
          });
}

void SiteChecker::done(const SiteFacts& facts)
{
    --m_active;
    emit checked(facts);
    if (m_running && !m_timer.isActive()) {
        m_timer.start(m_pause);
    }
}

void SiteChecker::lookup(const QString& host, const LookupDone& done)
{
    QHostInfo::lookupHost(host, this, [done](const QHostInfo& info) {
        done(info.error() == QHostInfo::NoError && !info.addresses().isEmpty());
    });
}

bool SiteChecker::mayFollow(const QUrl& from, const QUrl& to) const
{
    return isPublic(to.host())
           && (to.scheme() == QLatin1String("https")
               || (to.scheme() == QLatin1String("http") && from.scheme() == QLatin1String("http")));
}

void SiteChecker::fetch(const QUrl& url, qint64 maxSize, const FetchDone& done)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setMaximumRedirectsAllowed(6);
    request.setTransferTimeout(Timeout);
    // The same for everybody, so that it says nothing about this computer
    request.setRawHeader("User-Agent", "Mozilla/5.0 (compatible; KeePassXL)");
    request.setRawHeader("Accept-Language", "en");

    auto* reply = m_network->get(request);
    auto answer = QSharedPointer<Answer>::create();
    auto previous = QSharedPointer<QUrl>::create(url);
    connect(reply, &QNetworkReply::redirected, this, [this, reply, answer, previous](const QUrl& target) {
        const auto next = previous->resolved(target);
        if (mayFollow(*previous, next)) {
            *previous = next;
            emit reply->redirectAllowed();
        } else {
            answer->blocked = true;
            QMetaObject::invokeMethod(reply, &QNetworkReply::abort, Qt::QueuedConnection);
        }
    });
    connect(reply, &QNetworkReply::sslErrors, this, [answer](const QList<QSslError>&) {
        answer->badCertificate = true; // and it isn't ignored, so it ends here
    });
    connect(reply, &QIODevice::readyRead, this, [reply, answer, maxSize] {
        answer->body += reply->read(maxSize - answer->body.size());
        if (answer->body.size() >= maxSize) {
            // Enough. Not right now, because it is in the middle of something.
            QMetaObject::invokeMethod(reply, &QNetworkReply::abort, Qt::QueuedConnection);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, answer, previous, done] {
        answer->status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        answer->url = *previous;
        if (answer->blocked && !answer->status) {
            answer->status = 302; // it is there, but it doesn't lead anywhere useful
        }
        reply->deleteLater();
        done(*answer);
    });
}
