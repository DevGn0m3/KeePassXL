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

#include "MasterPassword.h"

#include "TemplateGenerator.h"
#include "core/PasswordHealth.h"

#include <QDate>
#include <QHash>
#include <QVector>

#include <cmath>

namespace
{
    constexpr int LongestPassword = 256;

    // What people start from, and the word lists don't have. Without accents.
    const char* const CommonWords =
        "contrasena contraseña clave password passwort senha motdepasse secreto secret admin administrador usuario user "
        "root master maestra login acceso keepass keepassxc keepassxl bitwarden windows linux google facebook "
        "instagram whatsapp hola hello bienvenido welcome teamo teamomucho iloveyou amor love princesa princess dragon "
        "monkey sunshine shadow superman batman pokemon naruto starwars matrix football futbol soccer baseball "
        "boca bocajuniors river riverplate racing independiente sanlorenzo barcelona barca realmadrid messi maradona "
        "ronaldo argentina mexico colombia chile peru uruguay espana brasil venezuela ecuador bolivia paraguay "
        "buenosaires cordoba rosario mendoza madrid bogota lima santiago "
        "juan jose maria carlos luis jorge miguel pedro pablo diego federico fede martin matias nicolas nico lucas "
        "santiago sebastian alejandro ale fernando francisco fran gabriel gaston gonzalo guillermo gustavo hernan "
        "ignacio nacho javier joaquin leandro leonardo leo marcelo marcos mariano mario mauricio maximiliano maxi "
        "oscar ramiro raul ricardo roberto rodrigo ruben sergio tomas victor agustin agustina ana andrea antonella "
        "belen camila carla carolina caro cecilia claudia constanza daniela daniel eva florencia flor gabriela "
        "jimena josefina julia juliana julieta laura lucia luciana luna mariana martina micaela monica natalia "
        "paula patricia rocio romina sabrina silvia sofia valentina valeria vanesa veronica victoria "
        "michael john david james robert jennifer jessica ashley michelle amanda daniel thomas andrew joshua "
        "gomez gonzalez rodriguez fernandez lopez martinez garcia perez sanchez romero diaz alvarez torres ruiz "
        "ramirez flores benitez acosta medina herrera suarez aguirre gimenez gutierrez pereyra rojas molina castro "
        "enero febrero marzo abril mayo junio julio agosto septiembre octubre noviembre diciembre "
        "lunes martes miercoles jueves viernes sabado domingo primavera verano otono invierno "
        "january february march april june july august september october november december monday friday sunday "
        "summer winter spring autumn toby firulais rocky simba lola negro negra coco";

    const QStringList KeyboardRows = {"1234567890",
                                      "qwertyuiop",
                                      "asdfghjklñ",
                                      "zxcvbnm",
                                      "abcdefghijklmnopqrstuvwxyz",
                                      "1qaz2wsx3edc4rfv5tgb6yhn7ujm",
                                      "!@#$%^&*()"};

    enum Kind
    {
        Character,
        Word,
        CommonWord,
        Year,
        Date,
        Row,
        Repeated,
        Digits
    };

    struct Piece
    {
        double bits = INFINITY;
        int start = 0;
        Kind kind = Character;
    };

    // Lowercase and without accents, one character for each of the original
    QString plain(const QString& text)
    {
        QString result;
        result.reserve(text.size());
        for (const auto& character : text) {
            result += character.toLower().decomposition().isEmpty() ? character.toLower()
                                                                    : character.toLower().decomposition().at(0);
        }
        return result;
    }

    QString withoutLeet(QString text)
    {
        static const QString from("430157@$!");
        static const QString to("aeoist" "asi");
        for (auto& character : text) {
            const auto index = from.indexOf(character);
            if (index >= 0) {
                character = to.at(index);
            }
        }
        return text;
    }

    struct Dictionary
    {
        QHash<QString, float> words; // bits of choosing it from its list
        int common = 0;
        int longest = 0;

        void add(const QStringList& list, double leastBits = 0)
        {
            const auto bits = static_cast<float>(qMax(leastBits, std::log2(qMax(2, list.size()))));
            for (const auto& item : list) {
                const auto word = plain(item);
                if (word.size() < 3) {
                    continue;
                }
                longest = qMax(longest, word.size());
                const auto found = words.find(word);
                if (found == words.end()) {
                    words.insert(word, bits);
                } else if (bits < *found) {
                    *found = bits;
                }
            }
        }

        Dictionary()
        {
            const auto commonWords = QString::fromUtf8(CommonWords).split(' ');
            common = commonWords.size();
            words.reserve(150000);
            add(commonWords);
            for (const auto& path : TemplateGenerator::wordListPaths()) {
                // Some lists are short, but which of the lists it is has to be guessed as well
                add(TemplateGenerator::loadWordList(path), 12);
            }
        }
    };

    double alphabetBits(const QString& password)
    {
        bool lower = false;
        bool upper = false;
        bool digit = false;
        bool other = false;
        for (const auto& character : password) {
            lower |= character.isLower();
            upper |= character.isUpper();
            digit |= character.isDigit();
            other |= !character.isLetterOrNumber();
        }
        return std::log2(qMax(10, lower * 26 + upper * 26 + digit * 10 + other * 33));
    }

    // Capitals in the usual places cost little
    double capitalBits(const QString& text)
    {
        int upper = 0;
        for (const auto& character : text) {
            upper += character.isUpper();
        }
        if (upper == 0) {
            return 0;
        }
        return (upper == 1 && text.at(0).isUpper()) || upper == text.size() ? 1 : qMin(upper + 2, text.size());
    }

    bool isDate(const QString& digits)
    {
        for (const auto* format : {"ddMMyyyy", "MMddyyyy", "yyyyMMdd"}) {
            const auto date = QDate::fromString(digits, format);
            if (date.isValid() && date.year() >= 1900 && date.year() < 2100) {
                return true;
            }
        }
        return false;
    }

    bool isRow(const QString& text)
    {
        auto reversed = text;
        std::reverse(reversed.begin(), reversed.end());
        for (const auto& row : KeyboardRows) {
            if (row.contains(text) || row.contains(reversed)) {
                return true;
            }
        }
        return false;
    }
} // namespace

MasterPassword::MasterPassword(const QString& password)
{
    const auto text = password.left(LongestPassword);
    const int size = text.size();
    if (!size) {
        return;
    }
    const Dictionary dictionary;
    const auto lower = plain(text);
    const auto unleet = withoutLeet(lower);
    const auto characterBits = alphabetBits(text);

    // best[i]: the cheapest way to make the first i characters
    QVector<Piece> best(size + 1);
    best[0].bits = 0;
    const auto offer = [&best](int start, int end, double bits, Kind kind) {
        if (best[start].bits + bits < best[end].bits) {
            best[end].bits = best[start].bits + bits;
            best[end].start = start;
            best[end].kind = kind;
        }
    };
    for (int start = 0; start < size; ++start) {
        // A separator is chosen once, and then repeated
        const auto character = text.at(start);
        const bool separator = !character.isLetterOrNumber();
        if (separator && text.indexOf(character) < start) {
            offer(start, start + 1, 0.5, Character);
        } else {
            offer(start, start + 1, separator && QString(" -_.").contains(character) ? 2 : characterBits, Character);
        }

        int digits = 0;
        int repeated = 1;
        bool row = true;
        for (int length = 2; start + length <= size; ++length) {
            const auto end = start + length;
            const auto piece = lower.mid(start, length);
            if (length == 2) {
                digits = text.at(start).isDigit();
            }
            digits = digits == length - 1 && text.at(end - 1).isDigit() ? length : 0;
            repeated = repeated == length - 1 && text.at(end - 1) == text.at(start) ? length : 0;
            row = row && isRow(piece);

            if (digits) {
                offer(start, end, length * std::log2(10.0) + 1, Digits);
                const auto number = piece.toInt();
                if (length == 4 && number >= 1900 && number < 2100) {
                    offer(start, end, 7, Year);
                } else if (length == 8 && isDate(piece)) {
                    offer(start, end, 16, Date);
                }
            }
            if (repeated && length >= 3) {
                offer(start, end, characterBits + std::log2(length), Repeated);
            }
            if (row && length >= 3) {
                offer(start, end, 5 + std::log2(length), Row);
            }
            if (length >= 3 && length <= dictionary.longest) {
                const auto capitals = capitalBits(text.mid(start, length));
                auto found = dictionary.words.constFind(piece);
                double extra = capitals;
                if (found == dictionary.words.constEnd()) {
                    found = dictionary.words.constFind(unleet.mid(start, length));
                    extra += 2;
                }
                if (found != dictionary.words.constEnd()) {
                    const bool common = *found <= std::log2(dictionary.common) + 0.01;
                    offer(start, end, *found + extra, common ? CommonWord : Word);
                }
            } else if (!digits && !repeated && !row && length > dictionary.longest) {
                break;
            }
        }
    }

    m_bits = qMin(best[size].bits, PasswordHealth(password).entropy());

    for (int end = size; end > 0; end = best[end].start) {
        const auto& piece = best[end];
        const auto shown = text.mid(piece.start, end - piece.start);
        switch (piece.kind) {
        case CommonWord:
            m_patterns.prepend(tr("\"%1\": a name or word many people use").arg(shown));
            break;
        case Year:
            m_patterns.prepend(tr("\"%1\": a year").arg(shown));
            break;
        case Date:
            m_patterns.prepend(tr("\"%1\": a date").arg(shown));
            break;
        case Row:
            m_patterns.prepend(tr("\"%1\": in a row on the keyboard or the alphabet").arg(shown));
            break;
        case Repeated:
            m_patterns.prepend(tr("\"%1\": repeated").arg(shown));
            break;
        case Word:
            // Normal in a passphrase, unless it is disguised
            if (!dictionary.words.contains(plain(shown))) {
                m_patterns.prepend(tr("\"%1\": a word with letters changed, which is tried too").arg(shown));
            }
            break;
        case Character:
        case Digits:
            break;
        }
    }
    m_patterns.removeDuplicates();
}

bool MasterPassword::isStrong() const
{
    return m_bits >= TemplateGenerator::RecommendedBits;
}

QString MasterPassword::generate(const QString& language)
{
    const auto lists = TemplateGenerator::availableWordLists();
    auto list = language.section('_', 0, 0).toLower();
    if (language.startsWith(QLatin1String("pt"), Qt::CaseInsensitive)) {
        list = QStringLiteral("pt-br");
    }
    if (!lists.contains(list, Qt::CaseInsensitive)) {
        list = QStringLiteral("en");
    }
    const auto word = QStringLiteral("[Word:%1]").arg(list);
    auto text = word;
    TemplateGenerator generator;
    while (generator.setTemplate(text)) {
        // By chance it may have words that many people use, and then another one is better
        for (int attempt = 0; attempt < 5 && generator.entropy() >= TemplateGenerator::RecommendedBits; ++attempt) {
            const auto password = generator.generate();
            if (MasterPassword(password).isStrong()) {
                return password;
            }
        }
        text += '-' + word;
    }
    return {};
}

double MasterPassword::yearsToGuess(double bits, double milliseconds, int computers)
{
    return std::exp2(bits - 1) * milliseconds / 1000 / computers / (365.25 * 24 * 3600);
}
