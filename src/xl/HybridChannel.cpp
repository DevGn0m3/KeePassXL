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

#include "HybridChannel.h"

#include "SecretBytes.h"
#include "crypto/Random.h"

#include <QCryptographicHash>

#include <botan/kdf.h>
#include <botan/secmem.h>
#include <botan/sodium.h>
#include <botan/version.h>

#if BOTAN_VERSION_CODE >= BOTAN_VERSION_CODE_FOR(3, 6, 0) && defined(BOTAN_HAS_ML_KEM)
#define KPXL_ML_KEM
#include <botan/ml_kem.h>
#include <botan/pubkey.h>
#endif

using namespace Botan::Sodium;

namespace
{
    const QString Prefix = QStringLiteral("kpxl-hybrid-v1:");
    constexpr int MlKem1024Size = 1568; // both the public key and the ciphertext

    QByteArray sessionKeyBytes(const QString& sessionKey)
    {
        return QByteArray::fromBase64(sessionKey.mid(Prefix.size()).toLatin1());
    }

    const uint8_t* bytes(const QByteArray& data)
    {
        return reinterpret_cast<const uint8_t*>(data.constData());
    }

    uint8_t* bytes(QByteArray& data)
    {
        return reinterpret_cast<uint8_t*>(data.data());
    }
} // namespace

bool HybridChannel::isAvailable()
{
#ifdef KPXL_ML_KEM
    return true;
#else
    return false;
#endif
}

QString HybridChannel::accept(const QJsonObject& request,
                              const QString& serverPublicKey,
                              const QString& serverSecretKey,
                              QJsonObject& response)
{
#ifdef KPXL_ML_KEM
    const auto kemKey = QByteArray::fromBase64(request.value("pqPublicKey").toString().toLatin1());
    const auto clientKey = QByteArray::fromBase64(request.value("publicKey").toString().toLatin1());
    const auto serverKey = QByteArray::fromBase64(serverPublicKey.toLatin1());
    const SecretBytes serverSecret(QByteArray::fromBase64(serverSecretKey.toLatin1()));
    if (kemKey.size() != MlKem1024Size || clientKey.size() != crypto_box_PUBLICKEYBYTES
        || serverSecret.size() != crypto_box_SECRETKEYBYTES) {
        return {};
    }

    try {
        const Botan::ML_KEM_PublicKey kem(std::span<const uint8_t>(bytes(kemKey), kemKey.size()),
                                          Botan::ML_KEM_Mode(Botan::ML_KEM_Mode::ML_KEM_1024));
        Botan::PK_KEM_Encryptor encryptor(kem, "Raw");
        const auto encapsulated = encryptor.encrypt(*randomGen()->getRng());
        const QByteArray ciphertext(reinterpret_cast<const char*>(encapsulated.encapsulated_shared_key().data()),
                                    static_cast<int>(encapsulated.encapsulated_shared_key().size()));

        Botan::secure_vector<uint8_t> secret(crypto_box_BEFORENMBYTES);
        if (crypto_box_beforenm(secret.data(), bytes(clientKey), bytes(serverSecret)) != 0) {
            return {};
        }
        secret.insert(secret.end(), encapsulated.shared_key().begin(), encapsulated.shared_key().end());

        QCryptographicHash transcript(QCryptographicHash::Sha256);
        transcript.addData(clientKey);
        transcript.addData(serverKey);
        transcript.addData(kemKey);
        transcript.addData(ciphertext);
        const auto salt = transcript.result();
        const QByteArray info("KeePassXL hybrid channel v1");

        const auto kdf = Botan::KDF::create_or_throw("HKDF(SHA-256)");
        const auto key = kdf->derive_key(crypto_secretbox_KEYBYTES,
                                         secret.data(),
                                         secret.size(),
                                         bytes(salt),
                                         static_cast<size_t>(salt.size()),
                                         bytes(info),
                                         static_cast<size_t>(info.size()));

        response["pqCiphertext"] = QString::fromLatin1(ciphertext.toBase64());
        const SecretBytes keyBytes(QByteArray(reinterpret_cast<const char*>(key.data()), static_cast<int>(key.size())));
        return Prefix + QString::fromLatin1(SecretBytes(keyBytes.toBase64()));
    } catch (const std::exception& e) {
        qWarning("Post-quantum key exchange failed: %s", e.what());
        return {};
    }
#else
    Q_UNUSED(request)
    Q_UNUSED(serverPublicKey)
    Q_UNUSED(serverSecretKey)
    Q_UNUSED(response)
    return {};
#endif
}

bool HybridChannel::isSessionKey(const QString& secretKey)
{
    return secretKey.startsWith(Prefix);
}

QByteArray HybridChannel::encrypt(const QByteArray& message, const QByteArray& nonce, const QString& sessionKey)
{
    const SecretBytes key(sessionKeyBytes(sessionKey));
    if (key.size() != crypto_secretbox_KEYBYTES || nonce.size() != crypto_secretbox_NONCEBYTES) {
        return {};
    }
    QByteArray result(message.size() + static_cast<int>(crypto_secretbox_MACBYTES), Qt::Uninitialized);
    if (crypto_secretbox_easy(
            bytes(result), bytes(message), static_cast<size_t>(message.size()), bytes(nonce), bytes(key))
        != 0) {
        return {};
    }
    return result;
}

QByteArray HybridChannel::decrypt(const QByteArray& message, const QByteArray& nonce, const QString& sessionKey)
{
    const SecretBytes key(sessionKeyBytes(sessionKey));
    if (key.size() != crypto_secretbox_KEYBYTES || nonce.size() != crypto_secretbox_NONCEBYTES
        || message.size() < static_cast<int>(crypto_secretbox_MACBYTES)) {
        return {};
    }
    QByteArray result(message.size() - static_cast<int>(crypto_secretbox_MACBYTES), Qt::Uninitialized);
    if (crypto_secretbox_open_easy(
            bytes(result), bytes(message), static_cast<size_t>(message.size()), bytes(nonce), bytes(key))
        != 0) {
        return {};
    }
    return result;
}
