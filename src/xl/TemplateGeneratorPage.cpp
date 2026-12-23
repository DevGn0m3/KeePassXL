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

#include "TemplateGeneratorPage.h"

#include "ImportWordListDialog.h"
#include "core/Config.h"
#include "gui/styles/StateColorPalette.h"

#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace
{
    const QString TemplateKey = QStringLiteral("Generator/Template");

    QString settingsPath()
    {
        return QFileInfo(config()->getFileName()).absolutePath() + QStringLiteral("/keepassxl-extras.ini");
    }

    QString number(double value)
    {
        return QString::number(value, 'f', 1);
    }
} // namespace

TemplateGeneratorPage::TemplateGeneratorPage(QWidget* parent)
    : QWidget(parent)
    , m_template(new QLineEdit(this))
    , m_wordLists(new QComboBox(this))
    , m_audit(new QLabel(this))
    , m_warning(new QLabel(this))
{
    setObjectName("templateWidget");
    m_template->setObjectName("editTemplate");
    m_template->setAccessibleName(tr("Passphrase template"));
    m_template->setToolTip(tr("[Word:LIST] or [Word:LIST:title|upper|lower]: random word\n"
                              "[Pattern:dluas]: digit, lowercase, uppercase, alphanumeric, symbol\n"
                              "[Any:-_.]: one of these characters\n"
                              "Anything else is fixed text; write [[ for a literal ["));
    m_audit->setObjectName("labelTemplateAudit");
    m_audit->setWordWrap(true);
    m_audit->setTextFormat(Qt::PlainText);
    m_warning->setObjectName("labelTemplateWarning");
    m_warning->setWordWrap(true);
    m_warning->setTextFormat(Qt::PlainText);
    m_warning->setStyleSheet(
        QStringLiteral("QLabel { color: %1; font-weight: bold; }")
            .arg(StateColorPalette().color(StateColorPalette::ColorRole::False).name()));

    m_wordLists->setAccessibleName(tr("Wordlist"));
    refreshWordLists();

    auto* insertRow = new QHBoxLayout();
    auto addButton = [&](const QString& text, auto element) {
        auto* button = new QPushButton(text, this);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, [this, element] { insertElement(element()); });
        insertRow->addWidget(button);
    };
    insertRow->addWidget(m_wordLists);
    addButton(tr("Add word"), [this] { return QStringLiteral("[Word:%1]").arg(m_wordLists->currentText()); });
    addButton(tr("Add digits"), [] { return QStringLiteral("[Pattern:dd]"); });
    addButton(tr("Add symbol"), [] { return QStringLiteral("[Pattern:s]"); });
    addButton(tr("Reset"), [this] {
        m_template->clear();
        return TemplateGenerator::DefaultTemplate;
    });
    insertRow->addStretch();

    auto* importButton = new QPushButton(tr("Import dictionary…"), this);
    importButton->setObjectName("buttonImportWordList");
    importButton->setAutoDefault(false);
    importButton->setToolTip(tr("Turn a dictionary or any text in the language you want into a wordlist"));
    connect(importButton, &QPushButton::clicked, this, [this] {
        const auto name = ImportWordListDialog::run(this);
        if (!name.isEmpty()) {
            refreshWordLists();
            m_wordLists->setCurrentText(name);
            emit changed();
        }
    });
    insertRow->addWidget(importButton);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_template);
    layout->addLayout(insertRow);
    layout->addWidget(m_audit);
    layout->addWidget(m_warning);
    layout->addStretch();

    QSettings settings(settingsPath(), QSettings::IniFormat);
    m_template->setText(settings.value(TemplateKey, TemplateGenerator::DefaultTemplate).toString());
    m_template->setCursorPosition(0);
    connect(m_template, &QLineEdit::textChanged, this, &TemplateGeneratorPage::changed);
    reload();
}

const TemplateGenerator& TemplateGeneratorPage::generator() const
{
    return m_generator;
}

void TemplateGeneratorPage::refreshWordLists()
{
    const auto current = m_wordLists->currentText();
    m_wordLists->clear();
    m_wordLists->addItems(TemplateGenerator::availableWordLists());
    m_wordLists->setCurrentIndex(qMax(0, m_wordLists->findText(current)));
}

// Lists can also be added and removed in the Passphrase tab
void TemplateGeneratorPage::showEvent(QShowEvent* event)
{
    refreshWordLists();
    QWidget::showEvent(event);
}

void TemplateGeneratorPage::reload()
{
    m_generator.setTemplate(m_template->text());
    updateAudit();
}

void TemplateGeneratorPage::saveSettings() const
{
    if (m_generator.isValid()) {
        QSettings settings(settingsPath(), QSettings::IniFormat);
        settings.setValue(TemplateKey, m_template->text());
    }
}

void TemplateGeneratorPage::insertElement(const QString& element)
{
    m_template->insert(element);
    m_template->setFocus();
}

void TemplateGeneratorPage::updateAudit()
{
    if (!m_generator.isValid()) {
        m_audit->clear();
        m_warning->setText(m_generator.errorString());
        m_warning->show();
        return;
    }

    QStringList parts;
    for (const auto& slot : m_generator.slotDetails()) {
        parts << QStringLiteral("%1 %2").arg(slot.label, number(slot.bits));
    }
    auto text = tr("Guaranteed entropy: %1 bits").arg(number(m_generator.entropy()));
    text += '\n' + tr("Ideal quantum attack (Grover): %1 bits").arg(number(m_generator.groverBits()));
    text += '\n' + parts.join(QStringLiteral(" + "));
    if (m_generator.ambiguityLoss() > 0.0) {
        text += '\n'
                + tr("%1 bits subtracted: some words run together. Put a separator between them.")
                      .arg(number(m_generator.ambiguityLoss()));
    }
    m_audit->setText(text);

    const bool weak = m_generator.entropy() < TemplateGenerator::RecommendedBits;
    m_warning->setText(
        weak ? tr("Below the recommended %1 bits: add words.").arg(TemplateGenerator::RecommendedBits) : QString());
    m_warning->setVisible(weak);
}
