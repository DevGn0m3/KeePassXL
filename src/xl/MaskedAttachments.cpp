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

#include "MaskedAttachments.h"

#include "MaskedKey.h"
#include "SecretBytes.h"
#include "crypto/Random.h"

#include <QCryptographicHash>
#include <QHash>
#include <QMessageAuthenticationCode>
#include <QMutex>
#include <QMutexLocker>

#include <botan/stream_cipher.h>

#include <cstring>

namespace
{
    constexpr int KeySize = 32;

    // Each key is used for a single block, so the nonce can always be the same
    QByteArray crypt(const QByteArray& input, const QByteArray& key)
    {
        static const uint8_t nonce[12] = {};
        QByteArray output(input.size(), Qt::Uninitialized);
        const auto cipher = Botan::StreamCipher::create_or_throw("ChaCha(20)");
        cipher->set_key(reinterpret_cast<const uint8_t*>(key.constData()), static_cast<size_t>(key.size()));
        cipher->set_iv(nonce, sizeof(nonce));
        cipher->cipher(reinterpret_cast<const uint8_t*>(input.constData()),
                       reinterpret_cast<uint8_t*>(output.data()),
                       static_cast<size_t>(input.size()));
        return output;
    }

    // Blocks in use, by a hash of their contents. It is keyed so that a memory dump
    // can't tell whether a known file is there.
    struct Pool
    {
        QMutex mutex;
        QHash<QByteArray, QWeakPointer<const MaskedAttachments::Block>> blocks;
        const QByteArray key = randomGen()->randomArray(KeySize);
    };

    Pool& pool()
    {
        // Never destroyed, because entries may outlive the static objects
        static auto* instance = new Pool();
        return *instance;
    }
} // namespace

class MaskedAttachments::Block
{
public:
    Block(const QByteArray& data, QByteArray id)
        : m_id(std::move(id))
    {
        const SecretBytes key(randomGen()->randomArray(KeySize));
        m_key.assign(key);
        m_encrypted = crypt(data, key);
    }

    ~Block()
    {
        QMutexLocker locker(&pool().mutex);
        const auto it = pool().blocks.constFind(m_id);
        // Another one with the same contents may have taken its place already
        if (it != pool().blocks.constEnd() && it->isNull()) {
            pool().blocks.erase(it);
        }
    }

    QByteArray reveal() const
    {
        const SecretBytes key(m_key.reveal());
        return crypt(m_encrypted, key);
    }

    int size() const
    {
        return static_cast<int>(m_encrypted.size());
    }

private:
    const QByteArray m_id;
    MaskedKey m_key{0};
    QByteArray m_encrypted;
};

MaskedAttachments::Data::Data(const QByteArray& data)
{
    if (data.isEmpty()) {
        return;
    }
    const auto id = QMessageAuthenticationCode::hash(data, pool().key, QCryptographicHash::Blake2b_256);
    {
        QMutexLocker locker(&pool().mutex);
        m_block = pool().blocks.value(id).toStrongRef();
    }
    if (m_block) {
        return;
    }
    auto block = QSharedPointer<const Block>::create(data, id);
    QMutexLocker locker(&pool().mutex);
    m_block = pool().blocks.value(id).toStrongRef(); // from another thread, meanwhile
    if (!m_block) {
        m_block = block;
        pool().blocks.insert(id, block);
    }
    // Its destructor needs the mutex, if it wasn't used
    locker.unlock();
    block.reset();
}

MaskedAttachments::Data::operator QByteArray() const
{
    return m_block ? m_block->reveal() : QByteArray();
}

int MaskedAttachments::Data::size() const
{
    return m_block ? m_block->size() : 0;
}

bool MaskedAttachments::Data::operator==(const Data& other) const
{
    return m_block == other.m_block;
}

QByteArray MaskedAttachments::value(const QString& key) const
{
    return m_files.value(key);
}

int MaskedAttachments::size(const QString& key) const
{
    return m_files.value(key).size();
}

void MaskedAttachments::insert(const QString& key, const QByteArray& value)
{
    m_files.insert(key, Data(value));
}

void MaskedAttachments::remove(const QString& key)
{
    m_files.remove(key);
}

void MaskedAttachments::clear()
{
    m_files.clear();
}

bool MaskedAttachments::contains(const QString& key) const
{
    return m_files.contains(key);
}

bool MaskedAttachments::isEmpty() const
{
    return m_files.isEmpty();
}

QList<QString> MaskedAttachments::keys() const
{
    return m_files.keys();
}

QList<QByteArray> MaskedAttachments::values() const
{
    QList<QByteArray> result;
    for (const auto& file : m_files) {
        result.append(file);
    }
    return result;
}

MaskedAttachments::const_iterator MaskedAttachments::constBegin() const
{
    return const_iterator(m_files.constBegin());
}

MaskedAttachments::const_iterator MaskedAttachments::constEnd() const
{
    return const_iterator(m_files.constEnd());
}

bool MaskedAttachments::operator==(const MaskedAttachments& other) const
{
    return m_files == other.m_files;
}

bool MaskedAttachments::operator!=(const MaskedAttachments& other) const
{
    return !(*this == other);
}
