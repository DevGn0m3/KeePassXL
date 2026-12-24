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

#ifndef KEEPASSXL_BRANDTRANSLATOR_H
#define KEEPASSXL_BRANDTRANSLATOR_H

#include <QTranslator>

/**
 * Shows the program's own name in upstream's texts. Doing it when a text is shown
 * keeps the source and its 45 translations identical to upstream.
 *
 * References to KeePassXC's own things, like its browser extension, its team or
 * its links, are left alone.
 */
class BrandTranslator : public QTranslator
{
    Q_OBJECT

public:
    using QTranslator::QTranslator;

    QString
    translate(const char* context, const char* source, const char* disambiguation, int n) const override;
    bool isEmpty() const override;

    static QString rebrand(QString text);

    /// KeePassXL's own texts, from share/xl/keepassxl_*.ts
    static void installOwnTexts(const QStringList& languages, const QString& path);
};

#endif // KEEPASSXL_BRANDTRANSLATOR_H
