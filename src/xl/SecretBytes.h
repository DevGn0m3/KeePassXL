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

#ifndef KEEPASSXL_SECRETBYTES_H
#define KEEPASSXL_SECRETBYTES_H

#include <QByteArray>
#include <botan/mem_ops.h>

/**
 * QByteArray that wipes its contents when it goes out of scope. Wrap the
 * temporaries that hold keys with it: hash.addData(SecretBytes(key->rawKey())).
 * Data still shared with another QByteArray is left for that one to handle.
 */
class SecretBytes : public QByteArray
{
public:
    SecretBytes() = default;
    explicit SecretBytes(QByteArray&& other) noexcept
        : QByteArray(std::move(other))
    {
    }
    SecretBytes& operator=(QByteArray&& other)
    {
        wipe();
        QByteArray::operator=(std::move(other));
        return *this;
    }
    ~SecretBytes()
    {
        wipe();
    }
    Q_DISABLE_COPY(SecretBytes)

private:
    void wipe()
    {
        if (!isEmpty() && isDetached()) {
            Botan::secure_scrub_memory(data(), static_cast<size_t>(size()));
        }
    }
};

#endif // KEEPASSXL_SECRETBYTES_H
