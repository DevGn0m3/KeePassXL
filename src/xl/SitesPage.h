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

#ifndef KEEPASSXL_SITESPAGE_H
#define KEEPASSXL_SITESPAGE_H

#include "SiteChecker.h"
#include "gui/reports/ReportsDialog.h"

#include <QHash>
#include <QUuid>
#include <QWeakPointer>
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * Report of old accounts: which sites don't exist anymore, changed hands or need a
 * look, and a way to go through them one by one.
 */
class SitesWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SitesWidget(SiteChecker* checker, QWidget* parent = nullptr);

    void setDatabase(const QSharedPointer<Database>& db);

signals:
    void entryActivated(Entry* entry);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    struct Login
    {
        QUuid uuid;
        QString host;
    };

    void collect();
    void toggle();
    void add(const SiteFacts& facts);
    void refresh();
    void updateDetails();
    void updateButtons();

    QTreeWidgetItem* selected() const;
    Entry* entryOf(const QTreeWidgetItem* item) const;
    void selectNext();
    void openSite();
    void markWorking();
    void markForChange();
    void closeAccount();

    SiteChecker* const m_checker;
    QWeakPointer<Database> m_db;
    QList<Login> m_logins;
    QHash<QString, SiteFacts> m_facts; ///< Kept while the database is the same
    int m_pending = 0;

    QLabel* const m_summary;
    QProgressBar* const m_progress;
    QPushButton* const m_start;
    QTreeWidget* const m_tree;
    QLabel* const m_details;
    QPushButton* const m_open;
    QPushButton* const m_working;
    QPushButton* const m_change;
    QPushButton* const m_closed;
};

class SitesPage : public IReportsPage
{
public:
    static void addTo(ReportsDialog* dialog);

    QString name() override;
    QIcon icon() override;
    QWidget* createWidget() override;
    void loadSettings(QWidget* widget, QSharedPointer<Database> db) override;
    void saveSettings(QWidget* widget) override;

private:
    SitesWidget* const m_widget = new SitesWidget(new SiteChecker());
};

#endif // KEEPASSXL_SITESPAGE_H
