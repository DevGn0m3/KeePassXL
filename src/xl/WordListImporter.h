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

#ifndef KEEPASSXL_WORDLISTIMPORTER_H
#define KEEPASSXL_WORDLISTIMPORTER_H

#include <QCoreApplication>
#include <QStringList>

/**
 * Turns a file into a wordlist. Accepts wordlists, Hunspell .dic files, tables
 * whose first column is the word (CSV or TSV), and plain text in any language,
 * such as a book, which is often all there is for a language no longer spoken.
 */
class WordListImporter
{
    Q_DECLARE_TR_FUNCTIONS(WordListImporter)

public:
    struct Result
    {
        QStringList words; // sorted, without duplicates
        int discarded = 0; // distinct words that didn't qualify
    };

    static constexpr int MinWords = 100;
    static constexpr qint64 MaxFileSize = 64 * 1024 * 1024;

    // Reads a file as UTF-8, UTF-16 with a byte order mark, or else Latin-1
    static QString readText(const QString& path, QString* error = nullptr);

    /**
     * With plainLetters, words are reduced to a-z so they can be typed on any
     * keyboard: accents and apostrophes are dropped, þ becomes th, and so on.
     * Words in other scripts can't be reduced and are discarded.
     */
    static Result extract(const QString& text, bool plainLetters);
    static QString toPlainLetters(const QString& word);

    // A name that can be written inside [Word:...]
    static bool isValidName(const QString& name);
    static QString suggestedName(const QString& path);
    static bool save(const QString& name, const QStringList& words, QString* error = nullptr);
};

#endif // KEEPASSXL_WORDLISTIMPORTER_H
