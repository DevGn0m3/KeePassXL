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

#include "BrandTranslator.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>

#include <cstring>

QString BrandTranslator::rebrand(QString text)
{
    static const QRegularExpression name(
        QStringLiteral("(?<![/\\w.])KeePassXC(?![-_][Bb]rowser| Team|\\w|\\.org)"));
    return text.replace(name, QStringLiteral("KeePassXL"));
}

QString BrandTranslator::translate(const char* context, const char* source, const char* disambiguation, int n) const
{
    const auto text = QTranslator::translate(context, source, disambiguation, n);
    if (source && strstr(source, "KeePassXL")) {
        return text; // it is KeePassXL's own, so if it names KeePassXC it means KeePassXC
    }
    if (!text.isNull()) {
        return text.contains(QLatin1String("KeePassXC")) ? rebrand(text) : text;
    }
    // Not translated: only step in if the original text has the name
    return source && strstr(source, "KeePassXC") ? rebrand(QString::fromUtf8(source)) : text;
}

bool BrandTranslator::isEmpty() const
{
    return false;
}

void BrandTranslator::installOwnTexts(const QStringList& languages, const QString& path)
{
    for (const auto& language : languages) {
        const QLocale locale(language);
        if (locale.language() == QLocale::English) {
            return; // the texts in the source
        }
        auto* translator = new QTranslator(qApp);
        if (translator->load(locale, "keepassxl_", "", path)) {
            QCoreApplication::installTranslator(translator);
            return;
        }
        delete translator;
    }
}
