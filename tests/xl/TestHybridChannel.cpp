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

#include "browser/BrowserMessageBuilder.h"
#include "crypto/Crypto.h"
#include "crypto/Random.h"
#include "xl/HybridChannel.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QTest>

#include <botan/kdf.h>
#include <botan/sodium.h>
#include <botan/version.h>
#if BOTAN_VERSION_CODE >= BOTAN_VERSION_CODE_FOR(3, 6, 0) && defined(BOTAN_HAS_ML_KEM)
#define KPXL_ML_KEM
#include <botan/ml_kem.h>
#include <botan/pubkey.h>
#endif

class TestHybridChannel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
    }

    // Plays the extension's part with independent code
    void testExchange()
    {
#ifndef KPXL_ML_KEM
        QVERIFY(!HybridChannel::isAvailable());
        QSKIP("This Botan has no ML-KEM");
#else
        QVERIFY(HybridChannel::isAvailable());
        auto& rng = *randomGen()->getRng();
        const Botan::ML_KEM_PrivateKey kem(rng, Botan::ML_KEM_Mode(Botan::ML_KEM_Mode::ML_KEM_1024));
        const auto kemKey = kem.public_key_bits();
        const auto client = browserMessageBuilder()->getKeyPair();
        const auto server = browserMessageBuilder()->getKeyPair();
        const QByteArray kemKeyBytes(reinterpret_cast<const char*>(kemKey.data()), static_cast<int>(kemKey.size()));

        QJsonObject request{{"publicKey", client.first}, {"pqPublicKey", QString::fromLatin1(kemKeyBytes.toBase64())}};
        QJsonObject response;
        const auto session = HybridChannel::accept(request, server.first, server.second, response);
        QVERIFY(HybridChannel::isSessionKey(session));
        const auto ciphertext = QByteArray::fromBase64(response["pqCiphertext"].toString().toLatin1());
        QCOMPARE(ciphertext.size(), 1568);

        const auto clientSecret = QByteArray::fromBase64(client.second.toLatin1());
        const auto clientPublic = QByteArray::fromBase64(client.first.toLatin1());
        const auto serverPublic = QByteArray::fromBase64(server.first.toLatin1());
        auto raw = [](const QByteArray& data) { return reinterpret_cast<const uint8_t*>(data.constData()); };
        Botan::secure_vector<uint8_t> secret(32);
        QCOMPARE(Botan::Sodium::crypto_box_beforenm(secret.data(), raw(serverPublic), raw(clientSecret)), 0);
        Botan::PK_KEM_Decryptor decryptor(kem, rng, "Raw");
        const auto kemSecret = decryptor.decrypt(raw(ciphertext), ciphertext.size(), 32);
        secret.insert(secret.end(), kemSecret.begin(), kemSecret.end());
        const auto salt = QCryptographicHash::hash(clientPublic + serverPublic + kemKeyBytes + ciphertext,
                                                   QCryptographicHash::Sha256);
        const auto key = Botan::KDF::create_or_throw("HKDF(SHA-256)")
                             ->derive_key(32,
                                          secret.data(),
                                          secret.size(),
                                          raw(salt),
                                          static_cast<size_t>(salt.size()),
                                          reinterpret_cast<const uint8_t*>("KeePassXL hybrid channel v1"),
                                          27);
        QVERIFY(session.endsWith(QString::fromLatin1(
            QByteArray(reinterpret_cast<const char*>(key.data()), static_cast<int>(key.size())).toBase64())));

        // Another exchange with the same keys gives another session key
        QVERIFY(HybridChannel::accept(request, server.first, server.second, response) != session);

        // Written out for the extension's own test, when asked to
        if (qEnvironmentVariableIsSet("KPXL_VECTOR_IN")) {
            QFile in(qEnvironmentVariable("KPXL_VECTOR_IN"));
            QVERIFY(in.open(QIODevice::ReadOnly));
            auto vector = QJsonDocument::fromJson(in.readAll()).object();
            QJsonObject reply{{"publicKey", server.first}};
            const auto answer = HybridChannel::accept(vector, server.first, server.second, reply);
            QVERIFY(!answer.isEmpty());
            vector["serverPublicKey"] = server.first;
            vector["pqCiphertext"] = reply["pqCiphertext"];
            vector["sessionKey"] = answer.section(':', 1);
            const auto nonce = randomGen()->randomArray(24);
            vector["nonce"] = QString::fromLatin1(nonce.toBase64());
            vector["message"] =
                QString::fromLatin1(HybridChannel::encrypt("hello from KeePassXL", nonce, answer).toBase64());
            QFile out(qEnvironmentVariable("KPXL_VECTOR_OUT"));
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(QJsonDocument(vector).toJson());
        }
#endif
    }

    void testInvalidRequests()
    {
        const auto client = browserMessageBuilder()->getKeyPair();
        const auto server = browserMessageBuilder()->getKeyPair();
        for (const auto& kemKey : {QByteArray(), QByteArray("x"), QByteArray(1567, 'a'), QByteArray(1568, '\xff')}) {
            QJsonObject request{{"publicKey", client.first}, {"pqPublicKey", QString::fromLatin1(kemKey.toBase64())}};
            QJsonObject response;
            QVERIFY(HybridChannel::accept(request, server.first, server.second, response).isEmpty());
            QVERIFY(response.isEmpty());
        }
    }

    void testMessages()
    {
        const auto key = QString("kpxl-hybrid-v1:%1").arg(QString::fromLatin1(QByteArray(32, 'k').toBase64()));
        const auto nonce = QString::fromLatin1(QByteArray(24, 'n').toBase64());
        const QJsonObject message{{"action", "test"}, {"text", QString::fromUtf8("contraseña €")}};
        auto* builder = browserMessageBuilder();

        // Through upstream's functions, which is where the hooks are
        const auto encrypted = builder->encryptMessage(message, nonce, "unused", key);
        QVERIFY(!encrypted.isEmpty());
        QCOMPARE(builder->decryptMessage(encrypted, nonce, "unused", key), message);

        auto altered = QByteArray::fromBase64(encrypted.toLatin1());
        altered[altered.size() - 1] = static_cast<char>(altered.at(altered.size() - 1) ^ 1);
        QVERIFY(builder->decryptMessage(QString::fromLatin1(altered.toBase64()), nonce, "unused", key).isEmpty());
        QVERIFY(builder->decryptMessage(encrypted, nonce, "unused", key.left(30)).isEmpty());
        QVERIFY(builder->decryptMessage("AAAA", nonce, "unused", key).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestHybridChannel)
#include "TestHybridChannel.moc"
