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

#ifndef KEEPASSXL_IMPORTWORDLISTDIALOG_H
#define KEEPASSXL_IMPORTWORDLISTDIALOG_H

#include "WordListImporter.h"

#include <QDialog>

class QCheckBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;

class ImportWordListDialog : public QDialog
{
    Q_OBJECT

public:
    ImportWordListDialog(const QString& text, const QString& name, QWidget* parent = nullptr);

    // Asks for a file and imports it. Returns the new list's name, or empty if cancelled.
    static QString run(QWidget* parent);

    QString name() const;
    void accept() override;

private:
    void extract();
    void updateState();

    const QString m_text;
    WordListImporter::Result m_result;
    QLineEdit* m_name;
    QCheckBox* m_plainLetters;
    QLabel* m_summary;
    QLabel* m_notice;
    QDialogButtonBox* m_buttons;
};

#endif // KEEPASSXL_IMPORTWORDLISTDIALOG_H
