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

#ifndef KEEPASSXL_HYBRIDCHANNEL_H
#define KEEPASSXL_HYBRIDCHANNEL_H

#include <QJsonObject>
#include <QString>

/**
 * Hybrid post-quantum key exchange with the browser extension.
 *
 * The extension adds an ML-KEM-1024 public key to its "change-public-keys" request
 * and gets a ciphertext back. The session key is
 *
 *   HKDF-SHA-256(ikm  = X25519 shared key || ML-KEM shared secret,
 *                salt = SHA-256(client X25519 key || server X25519 key || ML-KEM key || ciphertext),
 *                info = "KeePassXL hybrid channel v1")
 *
 * so an attacker has to break both. Messages keep using XSalsa20-Poly1305, whose
 * 256-bit key is not affected. Extensions that don't send the key work as always.
 */
namespace HybridChannel
{
    // False when built with a Botan that has no ML-KEM
    bool isAvailable();
    // Adds the server's part to the response and returns the session key, or an empty
    // string if the request has no post-quantum key or it isn't valid.
    QString accept(const QJsonObject& request, const QString& serverPublicKey, const QString& serverSecretKey,
                   QJsonObject& response);

    // Session keys travel in upstream's "secret key" parameter, marked with a prefix
    bool isSessionKey(const QString& secretKey);
    QByteArray encrypt(const QByteArray& message, const QByteArray& nonce, const QString& sessionKey);
    QByteArray decrypt(const QByteArray& message, const QByteArray& nonce, const QString& sessionKey);
} // namespace HybridChannel

#endif // KEEPASSXL_HYBRIDCHANNEL_H
