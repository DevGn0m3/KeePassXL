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

#ifndef KEEPASSXL_TEMPLATEGENERATOR_H
#define KEEPASSXL_TEMPLATEGENERATOR_H

#include <QCoreApplication>
#include <QHash>
#include <QStringList>
#include <QVector>

/**
 * Generates passphrases from a template that mixes several wordlists,
 * character patterns and fixed text:
 *
 *   [Word:ES] [Word:EN:Title]-[Pattern:dds]
 *
 * [Word:LIST]        random word from LIST, unchanged
 * [Word:LIST:CASE]   same, with CASE one of lower, upper, title
 * [Pattern:CLASSES]  one random character per class letter:
 *                    d digit, l lowercase, u uppercase, a alphanumeric, s symbol
 * [Any:CHARS]        one random character out of CHARS
 * anything else      fixed text; write [[ for a literal [
 *
 * Only random choices count as entropy. The template is assumed to be known to
 * the attacker, so fixed text and the template's structure count as zero.
 */
class TemplateGenerator
{
    Q_DECLARE_TR_FUNCTIONS(TemplateGenerator)

public:
    struct Slot
    {
        QString label; // as written in the template
        double bits = 0.0;
    };

    static const QString DefaultTemplate;
    // Same limit PasswordHealth uses between "Weak" and "Good"
    static constexpr double RecommendedBits = 75.0;

    bool setTemplate(const QString& text);
    bool isValid() const;
    QString errorString() const;

    QString generate() const;

    /**
     * Guaranteed minimum entropy of the generated text, in bits.
     *
     * Equals the sum of the slots unless adjacent slots can produce the same
     * text in more than one way ("pan" + "adero" / "panadero" + ""), in which
     * case the worst possible loss is subtracted.
     */
    double entropy() const;
    double ambiguityLoss() const;
    /**
     * Search cost exponent for an ideal Grover attack: half the classical bits.
     * This is the attacker's best case. It ignores the key derivation function
     * and the fact that Grover's algorithm parallelizes poorly.
     */
    double groverBits() const;
    const QVector<Slot>& slotDetails() const;

    // Names usable in [Word:...], user lists first
    static QStringList availableWordLists();
    static QStringList wordListPaths();
    static QStringList loadWordList(const QString& path);

private:
    struct Token
    {
        QString literal; // used when choices is empty
        QStringList choices;
    };

    bool fail(const QString& error);
    bool addSlot(const QString& spec, QHash<QString, QStringList>& cache);
    void computeAmbiguity();
    static QString resolveWordList(const QString& name);

    QVector<Token> m_tokens;
    QVector<Slot> m_slots;
    double m_ambiguityLoss = 0.0;
    QString m_error;
};

#endif // KEEPASSXL_TEMPLATEGENERATOR_H
