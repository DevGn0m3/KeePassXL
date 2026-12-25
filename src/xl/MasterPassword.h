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

#ifndef KEEPASSXL_MASTERPASSWORD_H
#define KEEPASSXL_MASTERPASSWORD_H

#include <QCoreApplication>
#include <QStringList>

/**
 * How hard a master password is to guess for someone who knows how people make them:
 * words of any installed list, names, dates, keyboard rows, "3" instead of "e"...
 *
 * It is the cheapest way to build the password out of those pieces, and never more than
 * zxcvbn's estimate, which knows English but no other language. A sentence made of common
 * words still looks better than it is: only what was chosen at random can really be measured.
 */
class MasterPassword
{
    Q_DECLARE_TR_FUNCTIONS(MasterPassword)

public:
    explicit MasterPassword(const QString& password);

    double bits() const
    {
        return m_bits;
    }
    /// What gives it away, for example "2019: a year"
    const QStringList& patterns() const
    {
        return m_patterns;
    }
    bool isStrong() const;

    /// Words chosen at random, in the user's language if there is a list, with at least the recommended bits
    static QString generate(const QString& language);
    /// Years to find it on average, with this many computers and ms per attempt
    static double yearsToGuess(double bits, double milliseconds, int computers);

private:
    double m_bits = 0.0;
    QStringList m_patterns;
};

#endif // KEEPASSXL_MASTERPASSWORD_H
