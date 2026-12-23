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

#include "WordListImporter.h"

#include "core/Resources.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>

#include <algorithm>

namespace
{
    constexpr int MaxLength = 12;
    constexpr int MinPlainLength = 3;
} // namespace

QString WordListImporter::readText(const QString& path, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return {};
    }
    if (file.size() > MaxFileSize) {
        if (error) {
            *error = tr("The file is larger than %1 MiB.").arg(MaxFileSize / 1024 / 1024);
        }
        return {};
    }
    const auto data = file.readAll();

    const auto detected = QStringConverter::encodingForData(data);
    QStringDecoder decoder(detected.value_or(QStringConverter::Utf8));
    QString text = decoder.decode(data);
    if (decoder.hasError()) {
        text = QString::fromLatin1(data);
    }
    return text;
}

QString WordListImporter::toPlainLetters(const QString& word)
{
    static const QHash<QChar, QString> special = {
        {QChar(0x00DF), "ss"}, {QChar(0x00E6), "ae"}, {QChar(0x0153), "oe"}, {QChar(0x00FE), "th"},
        {QChar(0x00F0), "d"},  {QChar(0x00F8), "o"},  {QChar(0x0111), "d"},  {QChar(0x0142), "l"},
        {QChar(0x014B), "ng"}, {QChar(0x0131), "i"},  {QChar(0x0268), "i"},  {QChar(0x0289), "u"},
        {QChar(0x0195), "hw"}, {QChar(0x021D), "g"},  {QChar(0x01BF), "w"},
    };

    QString result;
    const auto decomposed = word.toLower().normalized(QString::NormalizationForm_KD);
    for (const auto& c : decomposed) {
        const auto category = c.category();
        if (c >= 'a' && c <= 'z') {
            result += c;
        } else if (special.contains(c)) {
            result += special[c];
        } else if (category == QChar::Letter_Modifier || category == QChar::Letter_Other || c.isMark()
                   || c.isPunct() || category == QChar::Symbol_Modifier) {
            // Letter_Other holds whole scripts, but also the glottal stop
            if (category == QChar::Letter_Other && c != QChar(0x0294)) {
                return {};
            }
        } else {
            return {};
        }
    }
    return result;
}

WordListImporter::Result WordListImporter::extract(const QString& text, bool plainLetters)
{
    // Letters and accents, with apostrophes and hyphens allowed inside the word
    static const QRegularExpression wordPattern(
        QStringLiteral("\\p{L}[\\p{L}\\p{M}]*(?:['\\x{2019}\\x{2BC}-][\\p{L}\\p{M}]+)*"),
        QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression lineBreak(QStringLiteral("[\\r\\n]+"));

    const auto lines = text.split(lineBreak, Qt::SkipEmptyParts);
    if (lines.isEmpty()) {
        return {};
    }

    // Hunspell dictionaries start with the number of entries and add flags after a slash
    bool isHunspell = false;
    lines.first().trimmed().toInt(&isHunspell);

    // A separator present in nearly every line means that this is a table
    QChar separator;
    for (const auto candidate : {QChar('\t'), QChar(';'), QChar(',')}) {
        const auto matching = std::count_if(
            lines.cbegin(), lines.cend(), [&](const QString& line) { return line.count(candidate) >= 1; });
        if (lines.size() >= 10 && matching >= lines.size() * 9 / 10) {
            separator = candidate;
            break;
        }
    }

    QSet<QString> seen;
    QSet<QString> accepted;
    QSet<QString> rejected;
    for (auto line : lines) {
        if (!separator.isNull()) {
            line = line.section(separator, 0, 0);
        }
        if (isHunspell) {
            line = line.section('/', 0, 0);
        }
        auto matches = wordPattern.globalMatch(line);
        while (matches.hasNext()) {
            const auto word = matches.next().captured().toLower().normalized(QString::NormalizationForm_C);
            if (seen.contains(word)) {
                continue;
            }
            seen.insert(word);
            const auto final = plainLetters ? toPlainLetters(word) : word;
            // Single characters are whole words in some scripts, but not in plain letters
            if (final.size() < (plainLetters ? MinPlainLength : 1) || final.size() > MaxLength) {
                rejected.insert(word);
            } else {
                accepted.insert(final);
            }
        }
    }

    Result result;
    result.words = QStringList(accepted.cbegin(), accepted.cend());
    std::sort(result.words.begin(), result.words.end());
    result.discarded = static_cast<int>(rejected.size());
    return result;
}

bool WordListImporter::isValidName(const QString& name)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_-]{0,39}$"));
    return valid.match(name).hasMatch();
}

QString WordListImporter::suggestedName(const QString& path)
{
    static const QRegularExpression invalid(QStringLiteral("[^a-z0-9_-]+"));
    auto name = QFileInfo(path).completeBaseName().toLower().normalized(QString::NormalizationForm_D);
    name.remove(QRegularExpression(QStringLiteral("\\p{M}")));
    name.replace(invalid, QStringLiteral("-"));
    while (name.startsWith('-') || name.startsWith('_')) {
        name.remove(0, 1);
    }
    name.truncate(40);
    while (name.endsWith('-')) {
        name.chop(1);
    }
    return name;
}

bool WordListImporter::save(const QString& name, const QStringList& words, QString* error)
{
    if (!isValidName(name)) {
        if (error) {
            *error = tr("Invalid name.");
        }
        return false;
    }
    QDir().mkpath(resources()->userWordlistPath(""));
    QSaveFile file(resources()->userWordlistPath(name + ".wordlist"));
    if (!file.open(QIODevice::WriteOnly) || file.write(words.join('\n').toUtf8() + '\n') < 0 || !file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}
