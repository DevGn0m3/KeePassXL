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

#ifndef KEEPASSXL_PEERIDENTITY_H
#define KEEPASSXL_PEERIDENTITY_H

#include <QString>

class QLocalSocket;

/**
 * Who is at the other end of the browser socket, according to the operating system.
 *
 * Browsers start keepassxc-proxy, and the proxy connects to us. Anyone can start
 * the proxy too, so what matters is the program that launched it.
 */
struct PeerIdentity
{
    bool supported = false; // false where this platform has no implementation
    bool genuineProxy = false; // the process connected is the proxy we installed
    QString proxyPath;

    QString launcherPath; // program that started the proxy, empty if unknown
    bool launcherProtected = false; // only an administrator can replace that program
    QString launcherSigner; // valid code signature's publisher (Windows)
    QString launcherHash; // SHA-256, only when the program could be replaced

    static PeerIdentity of(const QLocalSocket* socket, const QString& expectedProxy);

    // A browser we know, in a place that programs without privileges can't write to
    bool isKnownBrowser() const;
    bool isIdentified() const;
    // False if approving the program would approve anything it runs, like an interpreter
    bool canBeRemembered() const;
    // Identifies this peer in the list of allowed programs. Changes if the program is replaced.
    QString trustKey() const;
};

#endif // KEEPASSXL_PEERIDENTITY_H
