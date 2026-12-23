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

#include "ImportWordListDialog.h"

#include "TemplateGenerator.h"
#include "gui/FileDialog.h"
#include "gui/MessageBox.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>

ImportWordListDialog::ImportWordListDialog(const QString& text, const QString& name, QWidget* parent)
    : QDialog(parent)
    , m_text(text)
    , m_name(new QLineEdit(name, this))
    , m_plainLetters(new QCheckBox(tr("Reduce to letters a-z, which any keyboard can type"), this))
    , m_summary(new QLabel(this))
    , m_notice(new QLabel(this))
    , m_buttons(new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this))
{
    setWindowTitle(tr("Import dictionary"));
    m_name->setObjectName("editName");
    m_plainLetters->setObjectName("checkPlainLetters");
    m_summary->setObjectName("labelSummary");
    m_summary->setTextFormat(Qt::PlainText);
    m_summary->setWordWrap(true);
    m_notice->setObjectName("labelNotice");
    m_notice->setTextFormat(Qt::PlainText);
    m_notice->setWordWrap(true);

    auto* form = new QFormLayout();
    form->addRow(tr("Name:"), m_name);
    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_plainLetters);
    layout->addWidget(m_summary);
    layout->addWidget(m_notice);
    layout->addStretch();
    layout->addWidget(m_buttons);
    setMinimumWidth(460);

    // Start in the mode that suits the script
    m_plainLetters->setChecked(true);
    extract();
    if (m_result.words.size() < WordListImporter::MinWords) {
        m_plainLetters->setChecked(false);
        extract();
    }

    connect(m_plainLetters, &QCheckBox::toggled, this, &ImportWordListDialog::extract);
    connect(m_name, &QLineEdit::textChanged, this, &ImportWordListDialog::updateState);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &ImportWordListDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &ImportWordListDialog::reject);
}

QString ImportWordListDialog::run(QWidget* parent)
{
    const auto filter = QStringLiteral("%1 (*.txt *.dic *.wordlist *.asc *.csv *.tsv);;%2 (*)")
                            .arg(tr("Dictionaries and texts"), tr("All files"));
    const auto path = fileDialog()->getOpenFileName(parent, tr("Import dictionary"), "", filter);
    if (path.isEmpty()) {
        return {};
    }
    QString error;
    const auto text = WordListImporter::readText(path, &error);
    if (!error.isEmpty()) {
        MessageBox::critical(parent, tr("Failed to import dictionary"), error);
        return {};
    }
    ImportWordListDialog dialog(text, WordListImporter::suggestedName(path), parent);
    return dialog.exec() == QDialog::Accepted ? dialog.name() : QString();
}

QString ImportWordListDialog::name() const
{
    return m_name->text().toLower();
}

void ImportWordListDialog::extract()
{
    m_result = WordListImporter::extract(m_text, m_plainLetters->isChecked());
    updateState();
}

void ImportWordListDialog::updateState()
{
    const auto count = m_result.words.size();
    auto summary = tr("%1 words, %2 bits each. %3 discarded for their length or letters.")
                       .arg(count)
                       .arg(count > 0 ? std::log2(static_cast<double>(count)) : 0.0, 0, 'f', 1)
                       .arg(m_result.discarded);
    if (count > 0) {
        QStringList sample;
        for (int i = 0; i < 8; ++i) {
            sample << m_result.words.at(static_cast<int>(count * i / 8));
        }
        sample.removeDuplicates();
        summary += "\n" + tr("For example: %1").arg(sample.join(", "));
    }
    m_summary->setText(summary);

    QString notice;
    bool ok = false;
    if (count < WordListImporter::MinWords) {
        notice = tr("At least %1 different words are needed.").arg(WordListImporter::MinWords);
    } else if (!WordListImporter::isValidName(m_name->text())) {
        notice = tr("Use only letters a-z, digits, - and _ in the name.");
    } else {
        ok = true;
        if (TemplateGenerator::availableWordLists().contains(name(), Qt::CaseInsensitive)) {
            notice = tr("A list with this name exists. The new one will be used instead.");
        }
    }
    m_notice->setText(notice);
    m_notice->setVisible(!notice.isEmpty());
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
}

void ImportWordListDialog::accept()
{
    QString error;
    if (!WordListImporter::save(name(), m_result.words, &error)) {
        MessageBox::critical(this, tr("Failed to import dictionary"), error);
        return;
    }
    QDialog::accept();
}
