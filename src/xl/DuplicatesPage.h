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

#ifndef KEEPASSXL_DUPLICATESPAGE_H
#define KEEPASSXL_DUPLICATESPAGE_H

#include "DuplicateFinder.h"
#include "gui/reports/ReportsDialog.h"

#include <QUuid>
#include <QWeakPointer>
#include <QWidget>

class DatabaseWidget;
class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * Report with the repeated entries of a database, which can be merged from it.
 */
class DuplicatesWidget : public QWidget
{
    Q_OBJECT

public:
    explicit DuplicatesWidget(QWidget* parent = nullptr);

    void setDatabase(const QSharedPointer<Database>& db);
    void refresh();

    /// Offer to review the repeated entries, if there are any, after an import
    static void offerAfterImport(DatabaseWidget* dbWidget);

signals:
    void entryActivated(Entry* entry);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void addGroup(QTreeWidgetItem* section, const DuplicateGroup& group);
    QTreeWidgetItem* selectedGroupItem() const;
    Entry* selectedEntry() const;
    /// The entries of a row, or nothing if the database has changed since
    QList<Entry*> entriesOf(const QTreeWidgetItem* groupItem) const;
    void updateDetails();
    void mergeAllIdentical();
    void mergeSelected();
    void ignoreSelected();
    /// Make sure that nothing can be lost: recycle bin and a copy of the file
    bool prepareToMerge();
    void finish(int merged, int removed);

    QWeakPointer<Database> m_db;
    QString m_backup;
    QLabel* const m_summary;
    QTreeWidget* const m_tree;
    QLabel* const m_details;
    QPushButton* const m_mergeAll;
    QPushButton* const m_merge;
    QPushButton* const m_ignore;
    int m_identical = 0;
};

class DuplicatesPage : public IReportsPage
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
    DuplicatesWidget* const m_widget = new DuplicatesWidget();
};

#endif // KEEPASSXL_DUPLICATESPAGE_H
