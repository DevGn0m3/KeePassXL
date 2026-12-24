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

#include "MaskedText.h"

#include "crypto/Random.h"

MaskedText::MaskedText(const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    const auto size = static_cast<int>(text.size() * static_cast<int>(sizeof(QChar)));
    const auto* in = reinterpret_cast<const char*>(text.constData());
    m_mask = randomGen()->randomArray(size);
    m_masked = QByteArray(size, Qt::Uninitialized);
    auto* out = m_masked.data();
    for (int i = 0; i < size; ++i) {
        out[i] = static_cast<char>(in[i] ^ m_mask.at(i));
    }
}

MaskedText::MaskedText(const char* text)
    : MaskedText(QString::fromUtf8(text))
{
}

MaskedText::operator QString() const
{
    QString text(m_masked.size() / static_cast<int>(sizeof(QChar)), Qt::Uninitialized);
    auto* out = reinterpret_cast<char*>(text.data());
    for (int i = 0; i < m_masked.size(); ++i) {
        out[i] = static_cast<char>(m_masked.at(i) ^ m_mask.at(i));
    }
    return text;
}

QByteArray MaskedText::toLatin1() const
{
    return QString(*this).toLatin1();
}

bool MaskedText::isEmpty() const
{
    return m_masked.isEmpty();
}

bool MaskedText::operator==(const MaskedText& other) const
{
    return QString(*this) == QString(other);
}

bool MaskedText::operator!=(const MaskedText& other) const
{
    return !(*this == other);
}

bool MaskedText::operator<(const MaskedText& other) const
{
    return QString(*this) < QString(other);
}

bool MaskedText::operator==(const QString& other) const
{
    return QString(*this) == other;
}
