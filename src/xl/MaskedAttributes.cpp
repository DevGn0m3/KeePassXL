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

#include "MaskedAttributes.h"

#include "core/EntryAttributes.h"
#include "crypto/Random.h"

namespace
{
    bool isSecret(const QString& key)
    {
        return key != EntryAttributes::TitleKey && key != EntryAttributes::UserNameKey
               && key != EntryAttributes::URLKey && key != EntryAttributes::NotesKey;
    }
} // namespace

QString MaskedAttributes::Field::reveal() const
{
    if (masked.isEmpty()) {
        return plain;
    }
    QString result(masked.size() / static_cast<int>(sizeof(QChar)), Qt::Uninitialized);
    auto* out = reinterpret_cast<char*>(result.data());
    const auto* a = masked.constData();
    const auto* b = mask.constData();
    for (int i = 0; i < static_cast<int>(masked.size()); ++i) {
        out[i] = static_cast<char>(a[i] ^ b[i]);
    }
    return result;
}

QString MaskedAttributes::value(const QString& key) const
{
    const auto it = m_fields.constFind(key);
    return it == m_fields.constEnd() ? QString() : it->reveal();
}

void MaskedAttributes::insert(const QString& key, const QString& value)
{
    Field field;
    if (value.isEmpty() || !isSecret(key)) {
        field.plain = value;
    } else {
        const auto size = static_cast<int>(value.size() * static_cast<int>(sizeof(QChar)));
        const auto* in = reinterpret_cast<const char*>(value.constData());
        field.mask = randomGen()->randomArray(size);
        field.masked = QByteArray(size, Qt::Uninitialized);
        for (int i = 0; i < size; ++i) {
            field.masked[i] = static_cast<char>(in[i] ^ field.mask.at(i));
        }
    }
    m_fields.insert(key, field);
}

int MaskedAttributes::remove(const QString& key)
{
    return static_cast<int>(m_fields.remove(key));
}

void MaskedAttributes::clear()
{
    m_fields.clear();
}

bool MaskedAttributes::contains(const QString& key) const
{
    return m_fields.contains(key);
}

QList<QString> MaskedAttributes::keys() const
{
    return m_fields.keys();
}

QList<QString> MaskedAttributes::values() const
{
    QList<QString> result;
    for (const auto& field : m_fields) {
        result.append(field.reveal());
    }
    return result;
}

MaskedAttributes::const_iterator MaskedAttributes::constBegin() const
{
    return const_iterator(m_fields.constBegin());
}

MaskedAttributes::const_iterator MaskedAttributes::constEnd() const
{
    return const_iterator(m_fields.constEnd());
}

bool MaskedAttributes::operator==(const MaskedAttributes& other) const
{
    if (m_fields.size() != other.m_fields.size()) {
        return false;
    }
    for (auto a = m_fields.constBegin(), b = other.m_fields.constBegin(); a != m_fields.constEnd(); ++a, ++b) {
        if (a.key() != b.key()) {
            return false;
        }
        // Copies of an entry share the same mask
        if (a->masked == b->masked && a->mask == b->mask && a->plain == b->plain) {
            continue;
        }
        if (a->reveal() != b->reveal()) {
            return false;
        }
    }
    return true;
}

bool MaskedAttributes::operator!=(const MaskedAttributes& other) const
{
    return !(*this == other);
}
