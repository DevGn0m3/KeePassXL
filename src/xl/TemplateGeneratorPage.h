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

#ifndef KEEPASSXL_TEMPLATEGENERATORPAGE_H
#define KEEPASSXL_TEMPLATEGENERATORPAGE_H

#include "TemplateGenerator.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;

/**
 * "Template" tab of the password generator, with its entropy audit.
 * Settings live in their own file so upstream's Config stays untouched.
 */
class TemplateGeneratorPage : public QWidget
{
    Q_OBJECT

public:
    explicit TemplateGeneratorPage(QWidget* parent = nullptr);

    const TemplateGenerator& generator() const;
    void reload();
    void saveSettings() const;

signals:
    void changed();

protected:
    void showEvent(QShowEvent* event) override;

private:
    void refreshWordLists();
    void insertElement(const QString& element);
    void updateAudit();

    TemplateGenerator m_generator;
    QLineEdit* m_template;
    QComboBox* m_wordLists;
    QLabel* m_audit;
    QLabel* m_warning;
};

#endif // KEEPASSXL_TEMPLATEGENERATORPAGE_H
