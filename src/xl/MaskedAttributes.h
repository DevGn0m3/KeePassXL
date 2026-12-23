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

#ifndef KEEPASSXL_MASKEDATTRIBUTES_H
#define KEEPASSXL_MASKEDATTRIBUTES_H

#include <QMap>
#include <QString>

/**
 * Drop-in replacement for the map that holds an entry's fields. Passwords and
 * every additional attribute are kept XORed with a random mask, and only exist
 * in clear in the copy that value() returns. Title, user name, URL and notes are
 * kept as they are, because lists and searches read them all the time.
 *
 * As with MaskedKey, this protects against scanning memory and partial dumps, not
 * against someone who copies all of it and knows how to put both parts together.
 */
class MaskedAttributes
{
public:
    class const_iterator;

    QString value(const QString& key) const;
    void insert(const QString& key, const QString& value);
    int remove(const QString& key);
    void clear();
    bool contains(const QString& key) const;
    QList<QString> keys() const;
    QList<QString> values() const;

    const_iterator constBegin() const;
    const_iterator constEnd() const;

    bool operator==(const MaskedAttributes& other) const;
    bool operator!=(const MaskedAttributes& other) const;

private:
    struct Field
    {
        QString plain;
        QByteArray masked;
        QByteArray mask;

        QString reveal() const;
    };

    QMap<QString, Field> m_fields;

public:
    class const_iterator
    {
    public:
        const QString& key() const
        {
            return m_it.key();
        }
        QString value() const
        {
            return m_it.value().reveal();
        }
        const_iterator& operator++()
        {
            ++m_it;
            return *this;
        }
        bool operator!=(const const_iterator& other) const
        {
            return m_it != other.m_it;
        }

    private:
        friend class MaskedAttributes;
        explicit const_iterator(QMap<QString, Field>::const_iterator it)
            : m_it(it)
        {
        }
        QMap<QString, Field>::const_iterator m_it;
    };
};

#endif // KEEPASSXL_MASKEDATTRIBUTES_H
