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

#include "MaskedKey.h"

#include "ScrubbingFree.h"
#include "crypto/Random.h"

#include <QMutexLocker>

namespace
{
    // Runs at startup in every program that handles keys
    [[maybe_unused]] const bool s_scrubbingFree = installScrubbingFree();

    Botan::secure_vector<uint8_t> randomMask(size_t size)
    {
        Botan::secure_vector<uint8_t> mask(size);
        if (size > 0) {
            randomGen()->getRng()->randomize(mask.data(), mask.size());
        }
        return mask;
    }
} // namespace

MaskedKey::MaskedKey(int size)
{
    assign(QByteArray(size, '\0'));
}

void MaskedKey::assign(const QByteArray& data)
{
    const auto size = static_cast<size_t>(data.size());
    auto mask = randomMask(size);
    Botan::secure_vector<uint8_t> masked(size);
    for (size_t i = 0; i < size; ++i) {
        masked[i] = static_cast<uint8_t>(data.at(static_cast<int>(i))) ^ mask[i];
    }

    QMutexLocker locker(&m_mutex);
    m_mask.swap(mask);
    m_masked.swap(masked);
}

void MaskedKey::clear()
{
    assign({});
}

bool MaskedKey::isEmpty() const
{
    QMutexLocker locker(&m_mutex);
    return m_masked.empty();
}

QByteArray MaskedKey::reveal() const
{
    QMutexLocker locker(&m_mutex);
    remask();
    QByteArray data(static_cast<int>(m_masked.size()), Qt::Uninitialized);
    auto* out = data.data();
    for (size_t i = 0; i < m_masked.size(); ++i) {
        out[i] = static_cast<char>(m_masked[i] ^ m_mask[i]);
    }
    return data;
}

// Applies old ^ new to both halves, so the key never appears in the process
void MaskedKey::remask() const
{
    const auto change = randomMask(m_mask.size());
    for (size_t i = 0; i < change.size(); ++i) {
        m_masked[i] ^= change[i];
        m_mask[i] ^= change[i];
    }
}
