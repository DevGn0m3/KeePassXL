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

#ifndef KEEPASSXL_PROTECTIONPAGE_H
#define KEEPASSXL_PROTECTIONPAGE_H

#include "StrongKdf.h"
#include "gui/reports/ReportsDialog.h"

#include <QFutureWatcher>
#include <QWeakPointer>
#include <QWidget>

class PasswordEditWidget;
class PasswordWidget;
class QComboBox;
class QLabel;
class QPushButton;

/**
 * How well the file resists someone who has a copy of it, and a button to improve it.
 */
class ProtectionWidget : public QWidget
{
    Q_OBJECT

public:
    enum Rating
    {
        Unknown,
        Bad,
        Fair,
        Good
    };

    explicit ProtectionWidget(QWidget* parent = nullptr);
    ~ProtectionWidget() override;

    void setDatabase(const QSharedPointer<Database>& db);

    /// Offers a random passphrase if the new master password looks invented by a person.
    /// Returns false if the user has to look at it again.
    static bool acceptMasterPassword(PasswordEditWidget* widget);
    /// For after a weak one was rejected
    static void offerPassphrase(PasswordEditWidget* widget);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    static void fillPassphrase(PasswordEditWidget* widget);

    struct Row
    {
        QLabel* icon;
        QLabel* text;
    };

    Row addRow(class QGridLayout* grid, const QString& name);
    static void setRow(const Row& row, Rating rating, const QString& value, const QString& details);
    void refresh();
    void showCost();
    void checkPassword();
    void strengthen();
    bool strengthen(StrongKdf::Level level, QString& result);

    QWeakPointer<Database> m_db;
    QFutureWatcher<qint64> m_measurement;
    QSharedPointer<Kdf> m_measured;
    double m_passwordBits = 0.0;
    qint64 m_attempt = 0;

    Row m_cipher = {};
    Row m_cost = {};
    Row m_password = {};
    Row m_second = {};
    PasswordWidget* m_passwordEdit = nullptr;
    QPushButton* m_check = nullptr;
    QComboBox* m_level = nullptr;
    QPushButton* m_strengthen = nullptr;
    QPushButton* m_change = nullptr;
    QPushButton* m_kit = nullptr;
    QLabel* m_result = nullptr;
};

class ProtectionPage : public IReportsPage
{
public:
    /// Add the page to the reports of a database
    static void addTo(ReportsDialog* dialog);

    QString name() override;
    QIcon icon() override;
    QWidget* createWidget() override;
    void loadSettings(QWidget* widget, QSharedPointer<Database> db) override;
    void saveSettings(QWidget* widget) override;

private:
    ProtectionWidget* const m_widget = new ProtectionWidget();
};

#endif // KEEPASSXL_PROTECTIONPAGE_H
