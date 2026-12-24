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

#ifndef KEEPASSXL_MASKEDTEXT_H
#define KEEPASSXL_MASKEDTEXT_H

#include <QByteArray>
#include <QString>

/**
 * A short secret, such as a TOTP key, that takes the place of a QString and only
 * exists in clear in the copy that it is converted to. See MaskedAttributes.
 */
class MaskedText
{
public:
    MaskedText() = default;
    // Implicit, so that it can be assigned like a QString
    MaskedText(const QString& text);
    MaskedText(const char* text);

    operator QString() const;
    QByteArray toLatin1() const;
    bool isEmpty() const;

    bool operator==(const MaskedText& other) const;
    bool operator!=(const MaskedText& other) const;
    bool operator<(const MaskedText& other) const;
    bool operator==(const QString& other) const;
    friend bool operator==(const QString& a, const MaskedText& b)
    {
        return b == a;
    }

private:
    QByteArray m_masked;
    QByteArray m_mask;
};

#endif // KEEPASSXL_MASKEDTEXT_H
