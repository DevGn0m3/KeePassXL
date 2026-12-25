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

#include "TemplateGenerator.h"

#include "core/Resources.h"
#include "crypto/Random.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>

#include <algorithm>
#include <cmath>

const QString TemplateGenerator::DefaultTemplate =
    QStringLiteral("[Word:ES:title] [Word:EN] [Word:ES] [Word:DE] [Word:EN] [Word:ES] [Pattern:dd]");

namespace
{
    constexpr int MaxSlots = 100;

    const QStringList WordListSuffixes = {"wordlist", "txt", "asc"};

    QStringList uniqueSorted(QStringList list)
    {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
        return list;
    }

    QStringList splitChars(const QString& chars)
    {
        QStringList result;
        for (const auto codePoint : chars.toUcs4()) {
            const auto c = static_cast<char32_t>(codePoint);
            result << QString::fromUcs4(&c, 1);
        }
        return uniqueSorted(result);
    }

    QStringList patternClass(const QChar& c)
    {
        static const QString digits = QStringLiteral("0123456789");
        static const QString lower = QStringLiteral("abcdefghijklmnopqrstuvwxyz");
        static const QString symbols = QStringLiteral("!#$%&*+-./:;=?@^_~");
        switch (c.unicode()) {
        case 'd':
            return splitChars(digits);
        case 'l':
            return splitChars(lower);
        case 'u':
            return splitChars(lower.toUpper());
        case 'a':
            return splitChars(digits + lower + lower.toUpper());
        case 's':
            return splitChars(symbols);
        default:
            return {};
        }
    }

    // Longest chain of entries where each one is a prefix of the next.
    // In sorted order all the prefixes of an entry come before it, and the
    // stack always holds exactly the prefixes of the current entry.
    int longestPrefixChain(const QStringList& sorted)
    {
        int longest = 0;
        QStringList stack;
        for (const auto& entry : sorted) {
            while (!stack.isEmpty() && !entry.startsWith(stack.last())) {
                stack.removeLast();
            }
            stack.append(entry);
            longest = qMax(longest, static_cast<int>(stack.size()));
        }
        return longest;
    }
} // namespace

bool TemplateGenerator::fail(const QString& error)
{
    m_tokens.clear();
    m_slots.clear();
    m_ambiguityLoss = 0.0;
    m_error = error;
    return false;
}

bool TemplateGenerator::setTemplate(const QString& text)
{
    m_tokens.clear();
    m_slots.clear();
    m_ambiguityLoss = 0.0;
    m_error.clear();

    QHash<QString, QStringList> cache;
    QString literal;
    auto flushLiteral = [&] {
        if (!literal.isEmpty()) {
            m_tokens.append({literal, {}});
            literal.clear();
        }
    };

    for (int i = 0; i < text.size(); ++i) {
        if (text[i] != '[') {
            literal += text[i];
            continue;
        }
        if (i + 1 < text.size() && text[i + 1] == '[') {
            literal += '[';
            ++i;
            continue;
        }
        const int end = text.indexOf(']', i);
        if (end < 0) {
            return fail(tr("Missing ] after \"%1\"").arg(text.mid(i)));
        }
        flushLiteral();
        if (!addSlot(text.mid(i + 1, end - i - 1), cache)) {
            return false;
        }
        i = end;
    }
    flushLiteral();

    if (m_slots.isEmpty()) {
        return fail(tr("The template has no random element"));
    }
    computeAmbiguity();
    return true;
}

bool TemplateGenerator::addSlot(const QString& spec, QHash<QString, QStringList>& cache)
{
    const auto kind = spec.section(':', 0, 0).trimmed().toLower();
    const auto args = spec.section(':', 1);
    const auto label = QStringLiteral("[%1]").arg(spec);

    auto append = [&](const QStringList& choices) {
        m_tokens.append({{}, choices});
        return std::log2(static_cast<double>(choices.size()));
    };

    if (args.isEmpty()) {
        return fail(tr("Unknown element %1").arg(label));
    }
    if (m_tokens.size() >= 2 * MaxSlots || args.size() > MaxSlots) {
        return fail(tr("The template is too long"));
    }

    if (kind == "word") {
        const auto parts = args.split(':');
        const auto list = parts[0].trimmed();
        const auto wordCase = parts.value(1).trimmed().toLower();
        if (parts.size() > 2 || (parts.size() == 2 && !QStringList({"lower", "upper", "title"}).contains(wordCase))) {
            return fail(tr("Unknown option in %1").arg(label));
        }

        const auto key = list.toLower() + ':' + wordCase;
        if (!cache.contains(key)) {
            const auto path = resolveWordList(list);
            if (path.isEmpty()) {
                return fail(tr("Wordlist \"%1\" not found").arg(list));
            }
            auto words = loadWordList(path);
            for (auto& word : words) {
                if (wordCase == "lower") {
                    word = word.toLower();
                } else if (wordCase == "upper") {
                    word = word.toUpper();
                } else if (wordCase == "title") {
                    word = word.left(1).toUpper() + word.mid(1).toLower();
                }
            }
            // Changing case can make two words equal, so count them afterwards
            cache.insert(key, uniqueSorted(words));
        }
        const auto& words = cache[key];
        if (words.size() < 2) {
            return fail(tr("Wordlist \"%1\" has no usable words").arg(list));
        }
        m_slots.append({label, append(words)});
        return true;
    }

    if (kind == "pattern") {
        double bits = 0.0;
        for (const auto& c : args) {
            const auto choices = patternClass(c);
            if (choices.isEmpty()) {
                return fail(tr("Unknown pattern letter \"%1\" in %2").arg(c).arg(label));
            }
            bits += append(choices);
        }
        m_slots.append({label, bits});
        return true;
    }

    if (kind == "any") {
        const auto choices = splitChars(args);
        if (choices.size() < 2) {
            return fail(tr("%1 needs at least two different characters").arg(label));
        }
        m_slots.append({label, append(choices)});
        return true;
    }

    return fail(tr("Unknown element %1").arg(label));
}

/**
 * Reading a generated text left to right, a slot can only have been one of the
 * choices that, together with the fixed text after it, start the remaining text.
 * Those are nested prefixes, so the longest prefix chain bounds how many ways
 * there are to explain the same text. The last slot has a single explanation.
 */
void TemplateGenerator::computeAmbiguity()
{
    int last = m_tokens.size() - 1;
    while (last >= 0 && m_tokens[last].choices.isEmpty()) {
        --last;
    }
    QHash<QString, int> cache;
    for (int i = 0; i < last; ++i) {
        const auto& choices = m_tokens[i].choices;
        if (choices.isEmpty()) {
            continue;
        }
        const auto suffix = m_tokens[i + 1].literal;
        // Slots using the same list share its data, so the address identifies it
        const auto key = QString::number(reinterpret_cast<quintptr>(choices.constData())) + ' ' + suffix;
        if (!cache.contains(key)) {
            auto entries = choices;
            for (auto& entry : entries) {
                entry += suffix;
            }
            entries.sort();
            cache.insert(key, longestPrefixChain(entries));
        }
        m_ambiguityLoss += std::log2(static_cast<double>(cache[key]));
    }
}

bool TemplateGenerator::isValid() const
{
    return !m_slots.isEmpty();
}

QString TemplateGenerator::errorString() const
{
    return m_error;
}

QString TemplateGenerator::generate() const
{
    QString result;
    for (const auto& token : m_tokens) {
        if (token.choices.isEmpty()) {
            result += token.literal;
        } else {
            result += token.choices.at(randomGen()->randomUInt(static_cast<quint32>(token.choices.size())));
        }
    }
    return result;
}

double TemplateGenerator::entropy() const
{
    double bits = 0.0;
    for (const auto& slot : m_slots) {
        bits += slot.bits;
    }
    return qMax(0.0, bits - m_ambiguityLoss);
}

double TemplateGenerator::ambiguityLoss() const
{
    return m_ambiguityLoss;
}

double TemplateGenerator::groverBits() const
{
    return entropy() / 2.0;
}

const QVector<TemplateGenerator::Slot>& TemplateGenerator::slotDetails() const
{
    return m_slots;
}

QStringList TemplateGenerator::availableWordLists()
{
    QStringList names;
    for (const auto& dir : {resources()->userWordlistPath(""), resources()->wordlistPath("")}) {
        for (const auto& info : QDir(dir).entryInfoList(QDir::Files, QDir::Name)) {
            auto name = info.completeBaseName();
            if (name == "eff_large") {
                name = "en";
            }
            if (WordListSuffixes.contains(info.suffix().toLower()) && !names.contains(name, Qt::CaseInsensitive)) {
                names << name;
            }
        }
    }
    return names;
}

QStringList TemplateGenerator::wordListPaths()
{
    QStringList paths;
    for (const auto& name : availableWordLists()) {
        paths << resolveWordList(name);
    }
    return paths;
}

// Only matches names of existing files, so a template can't point elsewhere
QString TemplateGenerator::resolveWordList(const QString& name)
{
    for (const auto& dir : {resources()->userWordlistPath(""), resources()->wordlistPath("")}) {
        for (const auto& info : QDir(dir).entryInfoList(QDir::Files, QDir::Name)) {
            if (WordListSuffixes.contains(info.suffix().toLower())
                && info.completeBaseName().compare(name, Qt::CaseInsensitive) == 0) {
                return info.absoluteFilePath();
            }
        }
    }
    if (name.compare("en", Qt::CaseInsensitive) == 0) {
        return resolveWordList("eff_large");
    }
    return {};
}

// Accepts the same files as PassphraseGenerator: plain, numbered or PGP-signed
QStringList TemplateGenerator::loadWordList(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    static const QRegularExpression numbered("^[0-9]+(-[0-9]+)*\\s+(\\S+)$");
    QStringList words;
    QTextStream in(&file);
    auto line = in.readLine();
    const bool isSigned = line.startsWith("-----BEGIN PGP SIGNED MESSAGE-----");
    if (isSigned) {
        while (!line.isNull() && !line.trimmed().isEmpty()) {
            line = in.readLine();
        }
    }
    for (; !line.isNull(); line = in.readLine()) {
        if (isSigned && line.startsWith("-----BEGIN PGP SIGNATURE-----")) {
            break;
        }
        if (isSigned && line.startsWith("- ")) {
            line.remove(0, 2);
        }
        line = line.trimmed();
        line.replace(numbered, "\\2");
        if (!line.isEmpty()) {
            words << line.normalized(QString::NormalizationForm_C);
        }
    }
    return uniqueSorted(words);
}
