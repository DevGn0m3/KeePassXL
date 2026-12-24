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

#ifndef KEEPASSXL_MASKEDATTACHMENTS_H
#define KEEPASSXL_MASKEDATTACHMENTS_H

#include <QByteArray>
#include <QMap>
#include <QSharedPointer>
#include <QString>

/**
 * Drop-in replacement for the map that holds an entry's attachments. The files are
 * kept encrypted with a random key each, which is itself masked, and only exist in
 * clear in the copy that value() returns.
 *
 * Every version of an entry in its history has the same files, so equal contents
 * share a single block, as they did when they were copies of a QByteArray.
 */
class MaskedAttachments
{
public:
    class Block;

    /// The contents of a file. Its size is known without revealing them.
    class Data
    {
    public:
        Data() = default;
        explicit Data(const QByteArray& data);
        operator QByteArray() const;
        int size() const;
        bool operator==(const Data& other) const;

    private:
        QSharedPointer<const Block> m_block; ///< null if it is empty
    };

    class const_iterator
    {
    public:
        const QString& key() const
        {
            return m_it.key();
        }
        const Data& value() const
        {
            return m_it.value();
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
        friend class MaskedAttachments;
        explicit const_iterator(QMap<QString, Data>::const_iterator it)
            : m_it(it)
        {
        }
        QMap<QString, Data>::const_iterator m_it;
    };

    QByteArray value(const QString& key) const;
    int size(const QString& key) const;
    void insert(const QString& key, const QByteArray& value);
    void remove(const QString& key);
    void clear();
    bool contains(const QString& key) const;
    bool isEmpty() const;
    QList<QString> keys() const;
    QList<QByteArray> values() const;
    const_iterator constBegin() const;
    const_iterator constEnd() const;
    bool operator==(const MaskedAttachments& other) const;
    bool operator!=(const MaskedAttachments& other) const;

private:
    QMap<QString, Data> m_files;
};

#endif // KEEPASSXL_MASKEDATTACHMENTS_H
