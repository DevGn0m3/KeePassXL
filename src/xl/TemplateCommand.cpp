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

#include "TemplateCommand.h"

#include "TemplateGenerator.h"
#include "cli/Utils.h"

#include <QCommandLineParser>

static const QCommandLineOption ListsOption(QStringList() << "l" << "lists",
                                            QObject::tr("Show the available wordlists and exit."));

TemplateCommand::TemplateCommand()
{
    name = QStringLiteral("template");
    description = QObject::tr("Generate a passphrase from a multi-wordlist template.");
    options.append(ListsOption);
    optionalArguments.append({QStringLiteral("template"),
                              QObject::tr("Template, e.g. \"[Word:ES] [Word:EN:title] [Pattern:dd]\"."),
                              QStringLiteral("[template]")});
}

int TemplateCommand::execute(const QStringList& arguments)
{
    auto parser = getCommandLineParser(arguments);
    if (parser.isNull()) {
        return EXIT_FAILURE;
    }
    auto& out = Utils::STDOUT;
    auto& err = parser->isSet(Command::QuietOption) ? Utils::DEVNULL : Utils::STDERR;

    if (parser->isSet(ListsOption)) {
        out << TemplateGenerator::availableWordLists().join('\n') << Qt::endl;
        return EXIT_SUCCESS;
    }

    const auto args = parser->positionalArguments();
    TemplateGenerator generator;
    if (!generator.setTemplate(args.isEmpty() ? TemplateGenerator::DefaultTemplate : args.first())) {
        Utils::STDERR << generator.errorString() << Qt::endl;
        return EXIT_FAILURE;
    }

    // Entropy goes to stderr so the passphrase can be piped on its own
    err << QObject::tr("Guaranteed entropy: %1 bits (ideal quantum attack: %2)")
               .arg(QString::number(generator.entropy(), 'f', 1), QString::number(generator.groverBits(), 'f', 1))
        << Qt::endl;
    if (generator.entropy() < TemplateGenerator::RecommendedBits) {
        err << QObject::tr("Warning: below the recommended %1 bits.").arg(TemplateGenerator::RecommendedBits)
            << Qt::endl;
    }
    out << generator.generate() << Qt::endl;
    return EXIT_SUCCESS;
}
