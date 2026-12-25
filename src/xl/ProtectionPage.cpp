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

#include "ProtectionPage.h"

#include "EmergencyKit.h"
#include "MasterPassword.h"
#include "SecretBytes.h"
#include "TemplateGenerator.h"
#include "core/Clock.h"
#include "core/Config.h"
#include "core/CustomData.h"
#include "core/Database.h"
#include "core/Metadata.h"
#include "crypto/kdf/Argon2Kdf.h"
#include "format/KeePass2.h"
#include "gui/DatabaseWidget.h"
#include "gui/Icons.h"
#include "gui/MessageBox.h"
#include "gui/PasswordWidget.h"
#include "gui/databasekey/PasswordEditWidget.h"
#include "gui/styles/StateColorPalette.h"
#include "keys/CompositeKey.h"
#include "keys/FileKey.h"
#include "keys/PasswordKey.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <cmath>

namespace
{
    // The same as in DatabaseSettingsWidgetEncryption, where it is private
    const QString DecryptionTimeKey = QStringLiteral("KPXC_DECRYPTION_TIME_PREFERENCE");
    constexpr int Attackers = 10000; // computers like this one, to give an idea

    QString memoryText(int mebibytes)
    {
        return mebibytes >= 1024 && mebibytes % 1024 == 0 ? QStringLiteral("%1 GiB").arg(mebibytes / 1024)
                                                         : QStringLiteral("%1 MiB").arg(mebibytes);
    }

    QString timeText(double years)
    {
        if (years > 1e9) {
            return ProtectionWidget::tr("more than a billion years");
        }
        if (years >= 2) {
            return ProtectionWidget::tr("%1 years").arg(QLocale().toString(std::round(years), 'f', 0));
        }
        const auto days = years * 365.25;
        if (days >= 2) {
            return ProtectionWidget::tr("%1 days").arg(QLocale().toString(std::round(days), 'f', 0));
        }
        return ProtectionWidget::tr("less than two days");
    }

    DatabaseWidget* databaseWidgetOf(QWidget* widget)
    {
        while (widget) {
            if (auto* found = qobject_cast<DatabaseWidget*>(widget)) {
                return found;
            }
            widget = widget->parentWidget();
        }
        return nullptr;
    }

    QString list(const QStringList& items)
    {
        QString html;
        for (const auto& item : items) {
            html += QStringLiteral("<br>• ") + item.toHtmlEscaped();
        }
        return html;
    }
} // namespace

ProtectionWidget::ProtectionWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName("protectionWidget");

    auto* content = new QWidget();
    auto* layout = new QVBoxLayout(content);
    auto* summary = new QLabel(tr("What happens if someone gets a copy of this file, with an ordinary or a quantum "
                                  "computer, or with an AI that guesses passwords."));
    summary->setWordWrap(true);
    layout->addWidget(summary);

    auto* grid = new QGridLayout();
    grid->setColumnStretch(1, 1);
    grid->setVerticalSpacing(12);
    m_cipher = addRow(grid, "cipherText");
    m_cost = addRow(grid, "costText");
    m_password = addRow(grid, "passwordText");

    m_passwordEdit = new PasswordWidget();
    m_passwordEdit->setObjectName("masterPasswordEdit");
    m_check = new QPushButton(tr("Check"));
    m_check->setObjectName("checkButton");
    auto* check = new QHBoxLayout();
    check->addWidget(m_passwordEdit, 1);
    check->addWidget(m_check);
    grid->addLayout(check, grid->rowCount(), 1);
    m_second = addRow(grid, "secondText");
    layout->addLayout(grid);

    m_level = new QComboBox();
    m_level->setObjectName("levelComboBox");
    m_level->addItem(tr("Computers and Android (%1)").arg(memoryText(StrongKdf::Everyday)), StrongKdf::Everyday);
    m_level->addItem(tr("Also iPhone and iPad (%1)").arg(memoryText(StrongKdf::Phones)), StrongKdf::Phones);
    m_level->addItem(tr("Only computers (%1)").arg(memoryText(StrongKdf::Computers)), StrongKdf::Computers);
    m_level->setToolTip(tr("Memory that each attempt will need. Every device has to be able to use that much to open "
                           "the database."));
    m_strengthen = new QPushButton(tr("Strengthen…"));
    m_strengthen->setObjectName("strengthenButton");
    m_change = new QPushButton(tr("Change the password or add a key file…"));
    m_change->setObjectName("changeButton");
    auto* levelLabel = new QLabel(tr("I open it on:"));
    levelLabel->setBuddy(m_level);
    auto* buttons = new QHBoxLayout();
    buttons->addWidget(levelLabel);
    buttons->addWidget(m_level);
    buttons->addWidget(m_strengthen);
    buttons->addStretch();
    buttons->addWidget(m_change);

    m_result = new QLabel();
    m_result->setObjectName("resultText");
    m_result->setWordWrap(true);
    m_result->setTextFormat(Qt::PlainText);
    layout->addSpacing(6);
    layout->addLayout(buttons);
    layout->addWidget(m_result);

    auto* kit = new QLabel(tr("If you forget the password or lose the key file, nobody can open the database. The "
                              "emergency kit is a page to print, complete by hand and keep in a safe place."));
    kit->setWordWrap(true);
    m_kit = new QPushButton(tr("Emergency kit…"));
    m_kit->setObjectName("kitButton");
    layout->addSpacing(12);
    layout->addWidget(kit);
    layout->addWidget(m_kit, 0, Qt::AlignLeft);
    layout->addStretch();

    auto* scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    connect(m_check, &QPushButton::clicked, this, &ProtectionWidget::checkPassword);
    connect(m_strengthen, &QPushButton::clicked, this, [this] { strengthen(); });
    connect(m_change, &QPushButton::clicked, this, [this] {
        if (auto* widget = databaseWidgetOf(this)) {
            widget->switchToDatabaseSecurity();
        }
    });
    connect(m_kit, &QPushButton::clicked, this, [this] {
        if (const auto db = m_db.toStrongRef()) {
            EmergencyKit::offer(*db, this);
        }
    });
    connect(&m_measurement, &QFutureWatcher<qint64>::finished, this, [this] {
        m_attempt = m_measurement.result();
        showCost();
        if (m_passwordBits > 0) {
            checkPassword();
        }
    });
}

ProtectionWidget::~ProtectionWidget()
{
    m_measurement.waitForFinished();
}

ProtectionWidget::Row ProtectionWidget::addRow(QGridLayout* grid, const QString& name)
{
    Row row = {new QLabel(), new QLabel()};
    row.text->setObjectName(name);
    row.text->setWordWrap(true);
    row.text->setTextFormat(Qt::RichText);
    const auto index = grid->rowCount();
    grid->addWidget(row.icon, index, 0, Qt::AlignTop);
    grid->addWidget(row.text, index, 1);
    return row;
}

void ProtectionWidget::setRow(const Row& row, Rating rating, const QString& value, const QString& details)
{
    const StateColorPalette palette;
    QIcon icon;
    switch (rating) {
    case Unknown:
        icon = icons()->icon("system-help");
        break;
    case Bad:
        icon = icons()->icon("dialog-warning", true, palette.color(StateColorPalette::Error));
        break;
    case Fair:
        icon = icons()->icon("dialog-warning", true, palette.color(StateColorPalette::Warning));
        break;
    case Good:
        icon = icons()->icon("dialog-ok", true, palette.color(StateColorPalette::True));
        break;
    }
    row.icon->setPixmap(icon.pixmap(22, 22));
    row.text->setText(QStringLiteral("<b>%1</b><br>%2").arg(value.toHtmlEscaped(), details));
    row.text->setProperty("rating", rating);
}

void ProtectionWidget::setDatabase(const QSharedPointer<Database>& db)
{
    m_db = db;
    m_result->clear();
}

void ProtectionWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
}

void ProtectionWidget::hideEvent(QHideEvent* event)
{
    m_passwordEdit->clear();
    m_passwordBits = 0;
    m_result->clear();
    QWidget::hideEvent(event);
}

void ProtectionWidget::refresh()
{
    const auto db = m_db.toStrongRef();
    if (!db || !db->key() || !db->kdf()) {
        return;
    }

    setRow(m_cipher,
           Good,
           tr("Encryption: %1").arg(KeePass2::cipherToString(db->cipher())),
           tr("Nobody can break it by force, and neither can an AI. An ideal quantum computer would still need 2^128 "
              "steps, which is out of reach.")
               .toHtmlEscaped());

    const auto& key = db->key();
    const bool keyFile = key->getKey(FileKey::UUID) != nullptr;
    const bool hardware = !key->challengeResponseKeys().isEmpty();
    if (keyFile || hardware) {
        setRow(m_second,
               Good,
               hardware ? tr("Second factor: hardware key") : tr("Second factor: key file"),
               (hardware ? tr("Without it, guessing the password isn't enough.")
                         : tr("Without it, guessing the password isn't enough. Don't keep it next to the database, or "
                              "in the same cloud."))
                   .toHtmlEscaped());
    } else {
        setRow(m_second,
               Unknown,
               tr("Second factor: none"),
               tr("With a key file or a YubiKey, someone with a copy of the database can't open it even if they guess "
                  "the password. If you lose it, neither can you: keep a copy apart.")
                   .toHtmlEscaped());
    }

    const bool password = key->getKey(PasswordKey::UUID) != nullptr;
    m_passwordEdit->setVisible(password);
    m_check->setVisible(password);
    if (password) {
        setRow(m_password,
               Unknown,
               tr("Master password: not checked"),
               tr("This is where AI helps an attacker: it learns how people choose passwords. KeePassXL doesn't keep "
                  "yours, so write it to check it. It doesn't leave this computer.")
                   .toHtmlEscaped());
    } else {
        setRow(m_password,
               Fair,
               tr("Master password: none"),
               tr("Whoever has the file and the second factor can open it.").toHtmlEscaped());
    }

    // As long as opening the database
    m_attempt = 0;
    m_measured = db->kdf()->clone();
    showCost();
    m_measurement.setFuture(QtConcurrent::run([kdf = m_measured] { return StrongKdf::measure(*kdf); }));
}

void ProtectionWidget::showCost()
{
    const auto db = m_db.toStrongRef();
    if (!db || !m_measured) {
        return;
    }
    const auto memory = StrongKdf::memory(*m_measured);
    auto time = m_attempt ? tr("Each attempt takes %1 ms on this computer.").arg(m_attempt)
                          : tr("Measuring how long each attempt takes…");
    const auto name = KeePass2::kdfToString(m_measured->uuid());
    if (!memory) {
        setRow(m_cost,
               Bad,
               tr("Cost of each attempt: low (%1)").arg(name),
               (time + ' '
                + tr("It needs no memory, so a graphics card can make a great many attempts at once. Strengthen it."))
                   .toHtmlEscaped());
        return;
    }
    const auto details = tr("%1, %2 rounds").arg(memoryText(memory)).arg(m_measured->rounds());
    if (memory < StrongKdf::Phones) {
        setRow(m_cost,
               Bad,
               tr("Cost of each attempt: low (%1, %2)").arg(name, details),
               (time + ' ' + tr("It needs little memory. Strengthen it.")).toHtmlEscaped());
    } else if (memory < StrongKdf::Everyday) {
        setRow(m_cost,
               Fair,
               tr("Cost of each attempt: medium (%1, %2)").arg(name, details),
               (time + ' '
                + tr("The memory it needs slows down graphics cards. It can be more, unless you use it on an iPhone or "
                     "iPad."))
                   .toHtmlEscaped());
    } else {
        setRow(m_cost,
               Good,
               tr("Cost of each attempt: high (%1, %2)").arg(name, details),
               (time + ' ' + tr("The memory it needs leaves graphics cards without most of their advantage."))
                   .toHtmlEscaped());
    }
}

void ProtectionWidget::checkPassword()
{
    const auto db = m_db.toStrongRef();
    const auto text = m_passwordEdit->text();
    if (!db || !db->key() || text.isEmpty()) {
        return;
    }
    const auto current = db->key()->getKey(PasswordKey::UUID);
    if (!current || SecretBytes(PasswordKey(text).rawKey()) != SecretBytes(current->rawKey())) {
        m_passwordBits = 0;
        setRow(m_password,
               Unknown,
               tr("Master password: not checked"),
               tr("That isn't the password of this database.").toHtmlEscaped());
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const MasterPassword password(text);
    QApplication::restoreOverrideCursor();
    m_passwordBits = password.bits();

    auto details = tr("At most %1 bits. An ideal quantum attack would leave %2.")
                       .arg(m_passwordBits, 0, 'f', 0)
                       .arg(m_passwordBits / 2, 0, 'f', 0)
                       .toHtmlEscaped();
    if (m_attempt) {
        details += ' '
                   + tr("With %1 computers like this one, it would take %2 on average.")
                         .arg(QLocale().toString(Attackers),
                              timeText(MasterPassword::yearsToGuess(m_passwordBits, m_attempt, Attackers)))
                         .toHtmlEscaped();
    }
    details += "<br>";
    if (!password.patterns().isEmpty()) {
        details += tr("It has pieces that are guessed first:").toHtmlEscaped() + list(password.patterns());
    } else {
        details += tr("If you made it up yourself, it is worth less than that: only what was chosen at random can be "
                      "measured.")
                       .toHtmlEscaped();
    }
    const auto rating = m_passwordBits < 50 ? Bad : password.isStrong() ? Good : Fair;
    setRow(m_password,
           rating,
           rating == Good   ? tr("Master password: strong")
           : rating == Fair ? tr("Master password: can be better")
                            : tr("Master password: weak"),
           details);
}

void ProtectionWidget::strengthen()
{
    const auto db = m_db.toStrongRef();
    if (!db) {
        return;
    }
    const auto level = static_cast<StrongKdf::Level>(m_level->currentData().toInt());
    auto text = tr("Each attempt at guessing the password will need up to %1 of memory. KeePassXC, KeePass and other "
                   "programs that open KDBX 4 can use it as well as KeePassXL, but the devices where you open it need "
                   "that much memory.\n\n"
                   "The file is saved now, and a copy of the previous one is made first. Try it on your phone before "
                   "deleting that copy.")
                    .arg(memoryText(level));
    if (!db->key()->challengeResponseKeys().isEmpty()) {
        text += "\n\n" + tr("Your hardware key may ask you to touch it.");
    }
    if (MessageBox::question(this, tr("Strengthen"), text, MessageBox::Yes | MessageBox::Cancel, MessageBox::Yes)
        != MessageBox::Yes) {
        return;
    }
    QString result;
    strengthen(level, result);
    refresh();
    m_result->setText(result);
}

bool ProtectionWidget::strengthen(StrongKdf::Level level, QString& result)
{
    const auto db = m_db.toStrongRef();
    auto* widget = databaseWidgetOf(this);
    if (!db || !widget) {
        return false;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto kdf = StrongKdf::create(level);
    QApplication::restoreOverrideCursor();
    if (!StrongKdf::isWeaker(*db->kdf(), *kdf)) {
        result = tr("Nothing changed: it already is at least that strong on this computer.");
        return false;
    }

    QString backup;
    const QFileInfo file(db->filePath());
    if (!db->filePath().isEmpty() && file.exists()) {
        backup = file.dir().filePath(
            QStringLiteral("%1.before-strengthen-%2.%3")
                .arg(file.completeBaseName(), Clock::currentDateTime().toString("yyyyMMdd-HHmmss"), file.suffix()));
        if (!QFile::copy(file.absoluteFilePath(), backup)) {
            result = tr("Nothing changed, because %1 could not be written.").arg(backup);
            return false;
        }
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto previous = db->kdf()->clone();
    const bool changed = db->changeKdf(kdf);
    QApplication::restoreOverrideCursor();
    if (!changed) {
        result = tr("Nothing changed: the new key could not be calculated.");
        return false;
    }
    // The settings show how long opening it should take
    db->metadata()->customData()->set(DecryptionTimeKey, QString::number(StrongKdf::OpeningTime));

    if (!widget->save()) {
        result = tr("The database was strengthened, but it isn't saved yet.");
        return false;
    }

    // Open the new file as another program would. With a hardware key that would be another touch.
    if (db->key()->challengeResponseKeys().isEmpty() && !db->filePath().isEmpty()) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString error;
        const auto copy = QSharedPointer<Database>::create();
        const bool opens = copy->open(db->filePath(), db->key(), &error);
        QApplication::restoreOverrideCursor();
        if (!opens) {
            // Go back to what worked
            db->changeKdf(previous);
            widget->save();
            result = tr("The new file could not be opened (%1), so the previous protection was restored.").arg(error);
            return false;
        }
    }

    result = tr("Done. The new file was opened again to check it.");
    if (!db->key()->challengeResponseKeys().isEmpty()) {
        result = tr("Done.");
    }
    if (!backup.isEmpty()) {
        result += '\n' + tr("Copy of the previous file: %1").arg(QFileInfo(backup).fileName());
    }
    result += '\n'
              + tr("That copy, and any other old one, keeps the previous protection. When everything works, delete "
                   "them, also from the cloud.");
    return true;
}

void ProtectionWidget::offerPassphrase(PasswordEditWidget* widget)
{
    if (MessageBox::question(widget,
                             tr("Random passphrase"),
                             tr("Generate a passphrase with words chosen at random?"),
                             MessageBox::Yes | MessageBox::No,
                             MessageBox::Yes)
        == MessageBox::Yes) {
        fillPassphrase(widget);
    }
}

void ProtectionWidget::fillPassphrase(PasswordEditWidget* widget)
{
    auto language = config()->get(Config::GUI_Language).toString();
    if (language.isEmpty() || language == QLatin1String("system")) {
        language = QLocale::system().name();
    }
    const auto passphrase = MasterPassword::generate(language);
    if (passphrase.isEmpty()) {
        return;
    }
    for (const auto* name : {"enterPasswordEdit", "repeatPasswordEdit"}) {
        if (auto* edit = widget->findChild<PasswordWidget*>(name)) {
            edit->setText(passphrase);
        }
    }
    widget->setPasswordVisible(true);
    MessageBox::information(widget,
                            tr("Random passphrase"),
                            tr("This is your new passphrase:\n\n%1\n\nWrite it on paper and keep it in a safe place "
                               "until you know it by heart. Nobody can recover it. It isn't in use until you accept.")
                                .arg(passphrase));
}

bool ProtectionWidget::acceptMasterPassword(PasswordEditWidget* widget)
{
    auto* edit = widget->findChild<PasswordWidget*>("enterPasswordEdit");
    if (!edit) {
        return true;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const MasterPassword password(edit->text());
    QApplication::restoreOverrideCursor();
    if (password.isStrong()) {
        return true;
    }

    QMessageBox box(QMessageBox::Warning, tr("Master password"), {}, QMessageBox::NoButton, widget);
    box.setTextFormat(Qt::RichText);
    auto text = tr("This password looks invented by a person, and programs that use AI guess those first.").toHtmlEscaped();
    if (!password.patterns().isEmpty()) {
        text += "<br>" + list(password.patterns());
    }
    text += "<br><br>"
            + tr("It is worth at most %1 bits, and %2 are recommended. Words chosen at random are safer, and easier to "
                 "remember than they look.")
                  .arg(password.bits(), 0, 'f', 0)
                  .arg(TemplateGenerator::RecommendedBits, 0, 'f', 0)
                  .toHtmlEscaped();
    box.setText(text);
    auto* generate = box.addButton(tr("Generate a passphrase"), QMessageBox::AcceptRole);
    auto* keep = box.addButton(tr("Use mine"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(generate);
    box.exec();
    if (box.clickedButton() == generate) {
        fillPassphrase(widget);
        return false;
    }
    return box.clickedButton() == keep;
}

void ProtectionPage::addTo(ReportsDialog* dialog)
{
    dialog->addPage(QSharedPointer<ProtectionPage>::create());
}

QString ProtectionPage::name()
{
    return ProtectionWidget::tr("Protection");
}

QIcon ProtectionPage::icon()
{
    return icons()->icon("object-locked");
}

QWidget* ProtectionPage::createWidget()
{
    return m_widget;
}

void ProtectionPage::loadSettings(QWidget*, QSharedPointer<Database> db)
{
    m_widget->setDatabase(db);
}

void ProtectionPage::saveSettings(QWidget*)
{
}
