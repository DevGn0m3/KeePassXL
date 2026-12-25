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

#ifndef KEEPASSXL_STRONGKDF_H
#define KEEPASSXL_STRONGKDF_H

#include <QSharedPointer>

class Kdf;

/**
 * The key derivation function is what each attempt at guessing the master password costs.
 * What matters against graphics cards is the memory it needs, more than the time.
 *
 * Everything here is standard KDBX 4, so other programs can open the result.
 */
namespace StrongKdf
{
    /// Memory in MiB. The more, the better, as long as the weakest device can open it.
    enum Level
    {
        Phones = 64, // AutoFill on iPhone and iPad has very little memory
        Everyday = 256, // computers, and Android phones that aren't too old
        Computers = 1024
    };
    constexpr int OpeningTime = 1000; // ms on this computer
    constexpr int MinimumRounds = 3;

    /// Argon2id for this computer. Uses less than the level if it is too slow or has little memory.
    QSharedPointer<Kdf> create(Level level = Everyday);
    /// How long one attempt takes here, in ms. 0 if it can't be done.
    qint64 measure(const Kdf& kdf);
    /// Memory in MiB, or 0 for AES-KDF, which needs none
    int memory(const Kdf& kdf);
    /// Whether changing to the other one would make each attempt more expensive
    bool isWeaker(const Kdf& kdf, const Kdf& other);
} // namespace StrongKdf

#endif // KEEPASSXL_STRONGKDF_H
