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

#include "StrongKdf.h"

#include "crypto/kdf/Argon2Kdf.h"

#include <QElapsedTimer>
#include <QThread>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace
{
    // In MiB, or 0 if unknown
    quint64 physicalMemory()
    {
#ifdef Q_OS_WIN
        MEMORYSTATUSEX status = {};
        status.dwLength = sizeof(status);
        return GlobalMemoryStatusEx(&status) ? status.ullTotalPhys >> 20 : 0;
#elif defined(_SC_PHYS_PAGES)
        const auto pages = sysconf(_SC_PHYS_PAGES);
        const auto size = sysconf(_SC_PAGESIZE);
        return pages > 0 && size > 0 ? (static_cast<quint64>(pages) * static_cast<quint64>(size)) >> 20 : 0;
#else
        return 0;
#endif
    }

    const Argon2Kdf* asArgon2(const Kdf& kdf)
    {
        return dynamic_cast<const Argon2Kdf*>(&kdf);
    }
} // namespace

namespace StrongKdf
{
    qint64 measure(const Kdf& kdf)
    {
        QElapsedTimer timer;
        timer.start();
        QByteArray result;
        if (!kdf.transform(QByteArray(32, '\x7E'), result)) {
            return 0;
        }
        return qMax<qint64>(1, timer.elapsed());
    }

    QSharedPointer<Kdf> create(Level level)
    {
        auto kdf = QSharedPointer<Argon2Kdf>::create(Argon2Kdf::Type::Argon2id);
        kdf->setParallelism(qBound(1, QThread::idealThreadCount(), ARGON2_DEFAULT_PARALLELISM));
        kdf->randomizeSeed();

        auto mebibytes = static_cast<quint64>(level);
        const auto available = physicalMemory();
        while (mebibytes > Phones && available && mebibytes > available / 8) {
            mebibytes /= 2;
        }
        for (;; mebibytes /= 2) {
            kdf->setMemory(Argon2Kdf::toKibibytes(mebibytes));
            // The first round costs more, as the memory has to be obtained, so one isn't enough to measure
            kdf->setRounds(MinimumRounds);
            const auto time = measure(*kdf);
            const auto rounds = time ? OpeningTime * MinimumRounds / time : 0;
            if (rounds >= MinimumRounds || mebibytes <= Phones) {
                kdf->setRounds(static_cast<int>(qMax<qint64>(MinimumRounds, rounds)));
                return kdf;
            }
        }
    }

    int memory(const Kdf& kdf)
    {
        const auto* argon2 = asArgon2(kdf);
        return argon2 ? static_cast<int>(Argon2Kdf::toMebibytes(argon2->memory())) : 0;
    }

    bool isWeaker(const Kdf& kdf, const Kdf& other)
    {
        const auto* current = asArgon2(kdf);
        const auto* offered = asArgon2(other);
        if (!current || !offered) {
            return !current && offered;
        }
        // An attempt occupies this much memory during this many passes. The measured
        // rounds vary a little each time, which is not a reason to change anything.
        const auto cost = [](const Argon2Kdf* argon2) {
            return static_cast<double>(argon2->memory()) * argon2->rounds();
        };
        return current->memory() <= offered->memory() && cost(current) * 1.25 < cost(offered);
    }
} // namespace StrongKdf
