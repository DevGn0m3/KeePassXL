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

#ifndef KEEPASSXL_PEERGUARD_H
#define KEEPASSXL_PEERGUARD_H

#include "PeerIdentity.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>

#include <functional>

class QWidget;

/**
 * Decides which programs may talk to KeePassXL through the browser socket.
 *
 * Known browsers in protected locations pass. Anything else is held, unread,
 * until the user allows it. This stops a program that copied the extension's
 * keys from the browser profile. It can't stop code injected into the browser.
 */
class PeerGuard : public QObject
{
    Q_OBJECT

public:
    enum class Decision
    {
        Block,
        AllowOnce, // until KeePassXL closes, or only this connection if it can't be remembered
        AllowAlways
    };
    using Answer = std::function<void(Decision)>;
    using AskFunction = std::function<void(const PeerIdentity&, const Answer&)>;

    explicit PeerGuard(QObject* parent = nullptr);

    // Calls accepted, now or later, if the peer may connect. Otherwise closes the socket.
    void check(QLocalSocket* socket, const std::function<void()>& accepted);
    void check(QLocalSocket* socket, const PeerIdentity& peer, const std::function<void()>& accepted);
    void setAskFunction(const AskFunction& ask);

    static bool isEnabled();
    static void setEnabled(bool enabled);
    // Whether to answer the official extension even if KeePassXC does too
    static bool prefersKeePassXL();
    static QStringList allowedPeers();
    static void forgetAllowedPeers();

    // Adds the settings to the Advanced tab of the browser settings page
    static void describeExtension(class QLabel* label);
    static void addSettings(QWidget* page);

private:
    struct Request
    {
        QPointer<QLocalSocket> socket;
        std::function<void()> accepted;
    };

    void resolve(const PeerIdentity& peer, Decision decision);
    static void reject(QLocalSocket* socket);

    AskFunction m_ask;
    QHash<QString, QList<Request>> m_pending;
    QSet<QString> m_allowed;
    /// Changes each time that the user forgets the programs, also for the ones allowed only this time
    static inline int s_forgotten = 0;
    int m_forgotten = s_forgotten;
    QSet<QString> m_blocked;
};

#endif // KEEPASSXL_PEERGUARD_H
