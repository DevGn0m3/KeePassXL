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

#ifndef KEEPASSXL_MASKEDKEY_H
#define KEEPASSXL_MASKEDKEY_H

#include <botan/secmem.h>

#include <QByteArray>
#include <QMutex>

/**
 * Key material that is never at rest in clear: it is stored XORed with a random
 * mask of the same size, in a separate allocation, and the mask changes on every
 * access. Both halves use Botan's secure allocator, which locks them in RAM when
 * the system allows it and wipes them when freed.
 *
 * This defeats partial dumps, swapped pages and scanning for keys. It can't
 * stop someone who copies the whole memory and knows where both halves are.
 */
class MaskedKey
{
public:
    explicit MaskedKey(int size = 0);

    void assign(const QByteArray& data);
    void clear();
    bool isEmpty() const;
    // The caller gets the key in clear and must keep it as briefly as possible
    QByteArray reveal() const;

private:
    void remask() const;

    mutable QMutex m_mutex;
    mutable Botan::secure_vector<uint8_t> m_masked;
    mutable Botan::secure_vector<uint8_t> m_mask;
};

#endif // KEEPASSXL_MASKEDKEY_H
