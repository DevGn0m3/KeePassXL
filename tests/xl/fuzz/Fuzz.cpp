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

/**
 * Gives garbage to KeePassXL's own code that reads data from outside. The first byte chooses which.
 * It isn't a test: it runs for as long as you want, looking for crashes. See .github/workflows/xl-fuzz.yml
 */

#include "browser/BrowserAction.h"
#include "browser/BrowserMessageBuilder.h"
#include "core/Database.h"
#include "core/Group.h"
#include "crypto/Crypto.h"
#include "xl/DuplicateFinder.h"
#include "xl/HybridChannel.h"
#include "xl/MasterPassword.h"
#include "xl/SavedLogin.h"
#include "xl/SiteChecker.h"
#include "xl/TemplateGenerator.h"
#include "xl/WordListImporter.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QTemporaryFile>

namespace
{
    // Wrong results matter as much as crashes, and this makes the fuzzer stop on them
    void require(bool condition)
    {
        if (!condition) {
            abort();
        }
    }

    void channel(const QByteArray& data)
    {
        static const auto keys = browserMessageBuilder()->getKeyPair();
        static const auto client = browserMessageBuilder()->getKeyPair();
        // Raw, as the post-quantum key
        QJsonObject request;
        request["publicKey"] = client.first;
        request["pqPublicKey"] = QString::fromLatin1(data.toBase64());
        QJsonObject response;
        const auto session = HybridChannel::accept(request, keys.first, keys.second, response);
        require(session.isEmpty() || HybridChannel::isSessionKey(session));
        // As JSON, in which any field can have any type
        const auto json = QJsonDocument::fromJson(data).object();
        HybridChannel::accept(json, keys.first, keys.second, response);

        // Nothing opens without the key, and what is encrypted is what comes out
        static const auto valid = [] {
            QJsonObject answer;
            QJsonObject question;
            question["publicKey"] = client.first;
            question["pqPublicKey"] = QString::fromLatin1(QByteArray(1568, '\0').toBase64());
            return HybridChannel::accept(question, keys.first, keys.second, answer);
        }();
        if (!valid.isEmpty()) {
            require(HybridChannel::decrypt(data, data.left(24).leftJustified(24, 'n'), valid).isEmpty());
            const QByteArray nonce(24, 'n');
            const auto encrypted = HybridChannel::encrypt(data, nonce, valid);
            require(HybridChannel::decrypt(encrypted, nonce, valid) == data);
            HybridChannel::decrypt(data, data, valid);
        }
    }

    void browserMessage(const QByteArray& data)
    {
        BrowserAction action;
        action.processClientMessage(nullptr, QJsonDocument::fromJson(data).object());
    }

    void wordTemplate(const QByteArray& data)
    {
        TemplateGenerator generator;
        if (generator.setTemplate(QString::fromUtf8(data))) {
            require(generator.entropy() >= 0);
            require(!generator.generate().isNull());
        }
    }

    void dictionary(const QByteArray& data)
    {
        QTemporaryFile file;
        require(file.open() && file.write(data) == data.size() && file.flush());
        const auto text = WordListImporter::readText(file.fileName());
        const auto result = WordListImporter::extract(text, data.size() % 2);
        for (const auto& word : result.words) {
            require(!word.isEmpty() && !word.contains(' ') && !word.contains('\n'));
        }
        WordListImporter::suggestedName(text.left(300));
        TemplateGenerator::loadWordList(file.fileName());
    }

    void site(const QByteArray& data)
    {
        const auto text = QString::fromUtf8(data);
        const auto json = QJsonDocument::fromJson(data);
        SiteChecker::registrationDate(json);
        SiteChecker::registryOf(json, "example.com");
        SiteChecker::looksParked(QUrl(text), data);
        SiteChecker::isPublic(text);
        LoginSite::fromUrl(text);
    }

    void savedLogin(const QByteArray& data)
    {
        const auto parts = data.split('\n');
        const auto part = [&parts](int i) { return QString::fromUtf8(parts.value(i)); };
        Database db;
        for (int i = 0; i + 2 < parts.size() && i < 12; i += 3) {
            auto* entry = new Entry();
            entry->setUuid(QUuid::createUuid());
            entry->setGroup(db.rootGroup());
            entry->setUrl(part(i));
            entry->setUsername(part(i + 1));
            entry->setPassword(part(i + 2));
        }
        const auto found = SavedLogin::find(&db, {}, part(0), part(1), part(2));
        if (found.status == SavedLogin::Elsewhere) {
            require(found.entry);
            if (found.canAddSite(part(0))) {
                found.addSite(part(0));
            }
        }
        DuplicateFinder::find(db.rootGroup());
    }

    void masterPassword(const QByteArray& data)
    {
        const auto text = QString::fromUtf8(data.left(300));
        const MasterPassword password(text);
        require(password.bits() >= 0 && (text.isEmpty() || password.bits() < 1e6));
    }
} // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    static int count = 1;
    static char name[] = "fuzzxl";
    static char* arguments[] = {name, nullptr};
    static QCoreApplication app(count, arguments);
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString&) {});
    require(Crypto::init());
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* bytes, size_t size)
{
    // The master password loads every word list each time, so it is better to give it its own run
    static const auto only = qgetenv("KPXL_FUZZ_ONLY");
    if (size < 1 || (!only.isEmpty() && !only.contains(static_cast<char>(bytes[0])))) {
        return -1;
    }
    const auto data = QByteArray(reinterpret_cast<const char*>(bytes) + 1, static_cast<int>(size) - 1);
    switch (bytes[0]) {
    case 'c':
        channel(data);
        break;
    case 'b':
        browserMessage(data);
        break;
    case 't':
        wordTemplate(data);
        break;
    case 'd':
        dictionary(data);
        break;
    case 's':
        site(data);
        break;
    case 'l':
        savedLogin(data);
        break;
    case 'm':
        masterPassword(data);
        break;
    default:
        return -1; // not worth keeping
    }
    return 0;
}
