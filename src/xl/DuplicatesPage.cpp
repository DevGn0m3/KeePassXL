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

#include "DuplicatesPage.h"

#include "core/Clock.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "gui/CategoryListWidget.h"
#include "gui/DatabaseWidget.h"
#include "gui/Icons.h"
#include "gui/MessageBox.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScopeGuard>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    enum Column
    {
        TitleColumn,
        UserColumn,
        UrlColumn,
        FolderColumn,
        ModifiedColumn,
        ColumnCount
    };
    enum Role
    {
        UuidRole = Qt::UserRole,
        KindRole,
        DifferencesRole
    };

    QString shown(const Entry* entry, const QString& text)
    {
        return entry->resolveMultiplePlaceholders(text).simplified();
    }

    QString titleOf(const Entry* entry)
    {
        const auto title = shown(entry, entry->title());
        return title.isEmpty() ? shown(entry, entry->url()) : title;
    }

    bool isGroupItem(const QTreeWidgetItem* item)
    {
        return item && item->data(0, KindRole).isValid();
    }
} // namespace

DuplicatesWidget::DuplicatesWidget(QWidget* parent)
    : QWidget(parent)
    , m_summary(new QLabel(this))
    , m_tree(new QTreeWidget(this))
    , m_details(new QLabel(this))
    , m_mergeAll(new QPushButton(this))
    , m_merge(new QPushButton(this))
    , m_ignore(new QPushButton(tr("Not duplicates"), this))
{
    setObjectName("duplicatesWidget");
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::PlainText);

    m_tree->setObjectName("duplicatesTree");
    m_tree->setHeaderLabels({tr("Title"), tr("Username"), tr("URL"), tr("Group"), tr("Modified")});
    m_tree->setAlternatingRowColors(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setExpandsOnDoubleClick(false);
    m_tree->header()->setStretchLastSection(false);
    for (int column = 0; column < ColumnCount; ++column) {
        m_tree->header()->setSectionResizeMode(
            column, column == ModifiedColumn ? QHeaderView::ResizeToContents : QHeaderView::Stretch);
    }

    m_details->setObjectName("duplicatesDetails");
    m_details->setWordWrap(true);
    m_details->setTextFormat(Qt::PlainText);
    m_details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_details->setMinimumHeight(m_details->fontMetrics().lineSpacing() * 5);

    m_mergeAll->setObjectName("mergeAllButton");
    m_merge->setObjectName("mergeButton");
    m_ignore->setObjectName("ignoreButton");
    m_ignore->setToolTip(tr("Don't show these entries together again"));

    auto* buttons = new QHBoxLayout();
    buttons->addWidget(m_mergeAll);
    buttons->addStretch();
    buttons->addWidget(m_ignore);
    buttons->addWidget(m_merge);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_summary);
    layout->addWidget(m_tree, 1);
    layout->addWidget(m_details);
    layout->addLayout(buttons);

    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &DuplicatesWidget::updateDetails);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this] {
        if (auto* entry = selectedEntry()) {
            emit entryActivated(entry);
        }
    });
    connect(m_mergeAll, &QPushButton::clicked, this, &DuplicatesWidget::mergeAllIdentical);
    connect(m_merge, &QPushButton::clicked, this, &DuplicatesWidget::mergeSelected);
    connect(m_ignore, &QPushButton::clicked, this, &DuplicatesWidget::ignoreSelected);
    updateDetails();
}

void DuplicatesWidget::setDatabase(const QSharedPointer<Database>& db)
{
    m_db = db;
    m_backup.clear();
    m_tree->clear();
}

void DuplicatesWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_summary->setText(tr("Looking for repeated entries…"));
    QTimer::singleShot(0, this, &DuplicatesWidget::refresh);
}

void DuplicatesWidget::hideEvent(QHideEvent* event)
{
    // The database may be locked while this isn't shown
    m_tree->clear();
    QWidget::hideEvent(event);
}

void DuplicatesWidget::addGroup(QTreeWidgetItem* section, const DuplicateGroup& group)
{
    auto* item = new QTreeWidgetItem(section);
    const auto* first = group.entries.first();
    const auto sites = LoginSite::ofEntry(first);
    item->setText(TitleColumn,
                  QStringLiteral("%1 (%2)")
                      .arg(sites.isEmpty() ? titleOf(first) : sites.first().domain)
                      .arg(group.entries.size()));
    item->setText(UserColumn, shown(first, first->username()));
    item->setData(0, KindRole, group.kind);
    item->setData(0, DifferencesRole, group.differences);

    for (const auto* entry : group.entries) {
        auto* child = new QTreeWidgetItem(item);
        child->setText(TitleColumn, titleOf(entry));
        child->setText(UserColumn, shown(entry, entry->username()));
        child->setText(UrlColumn, shown(entry, entry->url()));
        child->setText(FolderColumn, entry->group()->hierarchy().mid(1).join(" / "));
        child->setText(
            ModifiedColumn,
            QLocale().toString(entry->timeInfo().lastModificationTime().toLocalTime(), QLocale::ShortFormat));
        for (int column = 0; column < ColumnCount; ++column) {
            child->setToolTip(column, child->text(column));
        }
        child->setIcon(TitleColumn, Icons::entryIconPixmap(entry));
        child->setData(0, UuidRole, entry->uuid());
    }
    // Conflicts need a choice, so their entries are in view
    item->setExpanded(group.kind == DuplicateGroup::Conflict);
}

void DuplicatesWidget::refresh()
{
    m_tree->clear();
    const auto db = m_db.toStrongRef();
    if (!db || !isVisible()) {
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto groups = DuplicateFinder::find(db->rootGroup());
    QApplication::restoreOverrideCursor();

    int counts[3] = {};
    int copies = 0;
    for (const auto& group : groups) {
        ++counts[group.kind];
        if (group.kind == DuplicateGroup::Identical) {
            copies += group.entries.size() - 1;
        }
    }
    m_identical = counts[DuplicateGroup::Identical];

    const QStringList names = {tr("Identical (%1)"), tr("Same login, with differences (%1)"), tr("Conflicts (%1)")};
    const QStringList hints = {tr("Same site, user and password, and nothing contradicts"),
                               tr("Check them before merging"),
                               tr("Same site and user, but another password: choose the one that works")};
    for (int kind = 0; kind < 3; ++kind) {
        if (!counts[kind]) {
            continue;
        }
        auto* section = new QTreeWidgetItem(m_tree);
        section->setText(TitleColumn, names[kind].arg(counts[kind]));
        section->setToolTip(TitleColumn, hints[kind]);
        section->setFirstColumnSpanned(true);
        section->setFlags(Qt::ItemIsEnabled);
        auto font = section->font(0);
        font.setBold(true);
        section->setFont(0, font);
        section->setExpanded(true);
        for (const auto& group : groups) {
            if (group.kind == kind) {
                addGroup(section, group);
            }
        }
    }

    if (groups.isEmpty()) {
        m_summary->setText(tr("There are no repeated entries."));
    } else if (copies) {
        m_summary->setText(tr("Exact copies that can be merged at once: %1.").arg(copies));
    } else {
        m_summary->setText(tr("There are no exact copies, but some entries need a look."));
    }
    m_mergeAll->setText(tr("Merge all identical (%1)").arg(m_identical));
    m_mergeAll->setEnabled(m_identical > 0);
    updateDetails();
}

QTreeWidgetItem* DuplicatesWidget::selectedGroupItem() const
{
    auto* item = m_tree->selectedItems().value(0);
    while (item && !isGroupItem(item)) {
        item = item->parent();
    }
    return item;
}

Entry* DuplicatesWidget::selectedEntry() const
{
    const auto* item = m_tree->selectedItems().value(0);
    const auto db = m_db.toStrongRef();
    if (!item || !db || !item->data(0, UuidRole).isValid()) {
        return nullptr;
    }
    return db->rootGroup()->findEntryByUuid(item->data(0, UuidRole).toUuid());
}

QList<Entry*> DuplicatesWidget::entriesOf(const QTreeWidgetItem* groupItem) const
{
    const auto db = m_db.toStrongRef();
    if (!db || !groupItem) {
        return {};
    }
    QSet<QUuid> uuids;
    for (int i = 0; i < groupItem->childCount(); ++i) {
        uuids << groupItem->child(i)->data(0, UuidRole).toUuid();
    }
    // Searched again, in case the browser or a synchronization changed something meanwhile
    for (const auto& group : DuplicateFinder::find(db->rootGroup())) {
        QSet<QUuid> found;
        for (const auto* entry : group.entries) {
            found << entry->uuid();
        }
        if (found == uuids && group.kind == groupItem->data(0, KindRole).toInt()) {
            return group.entries;
        }
    }
    return {};
}

void DuplicatesWidget::updateDetails()
{
    const auto* groupItem = selectedGroupItem();
    auto* selected = selectedEntry();
    const bool conflict = groupItem && groupItem->data(0, KindRole).toInt() == DuplicateGroup::Conflict;
    m_ignore->setEnabled(groupItem);
    m_merge->setEnabled(groupItem && (!conflict || selected));
    m_merge->setText(conflict ? tr("Keep this one") : tr("Merge"));

    if (!groupItem) {
        m_details->setText(tr("Select a group to see what merging it would do. Double-click an entry to open it."));
        return;
    }

    QStringList lines;
    const auto differences = groupItem->data(0, DifferencesRole).toInt();
    const QList<QPair<int, QString>> names = {{DuplicateGroup::Passwords, tr("password")},
                                              {DuplicateGroup::Totps, tr("TOTP")},
                                              {DuplicateGroup::Passkeys, tr("passkey")},
                                              {DuplicateGroup::Sites, tr("address")},
                                              {DuplicateGroup::Apps, tr("one is from an app")},
                                              {DuplicateGroup::Users, tr("username")},
                                              {DuplicateGroup::Titles, tr("title")},
                                              {DuplicateGroup::Notes, tr("notes")},
                                              {DuplicateGroup::Attachments, tr("attachments")},
                                              {DuplicateGroup::Attributes, tr("additional attributes")},
                                              {DuplicateGroup::AutoType, tr("Auto-Type")},
                                              {DuplicateGroup::Expiry, tr("expiration")}};
    QStringList different;
    for (const auto& name : names) {
        if (differences & name.first) {
            different << name.second;
        }
    }
    if (!different.isEmpty()) {
        lines << tr("Different: %1").arg(different.join(", "));
    }

    QList<Entry*> entries;
    if (const auto db = m_db.toStrongRef()) {
        for (int i = 0; i < groupItem->childCount(); ++i) {
            if (auto* entry = db->rootGroup()->findEntryByUuid(groupItem->child(i)->data(0, UuidRole).toUuid())) {
                entries << entry;
            }
        }
    }
    if (entries.isEmpty()) {
        return;
    }
    if (conflict && !selected) {
        lines << tr("Choose the entry to keep. If you don't know which password works, try them on the site first.");
        m_details->setText(lines.join('\n'));
        return;
    }

    auto* keep = selected ? selected : entries.first();
    entries.removeAll(keep);
    lines << tr("Kept: \"%1\", in %2").arg(titleOf(keep), keep->group()->hierarchy().join(" / "));
    const auto added = DuplicateFinder::merge(keep, entries, true);
    QStringList parts;
    if (added.username) {
        parts << tr("username");
    }
    if (!added.urls.isEmpty()) {
        parts << added.urls;
    }
    if (added.totp) {
        parts << tr("TOTP");
    }
    if (added.passkey) {
        parts << tr("passkey");
    }
    if (added.notes) {
        parts << tr("notes");
    }
    if (!added.titles.isEmpty()) {
        parts << tr("other titles, in the notes");
    }
    if (!added.attachments.isEmpty()) {
        parts << tr("attachments");
    }
    parts << added.attributes << added.tags;
    lines << (parts.isEmpty() ? tr("The others have nothing else to add.")
                              : tr("Added from the others: %1").arg(parts.join(", ")));
    lines << tr("Moved to the recycle bin: %1").arg(entries.size());
    m_details->setText(lines.join('\n'));
}

bool DuplicatesWidget::prepareToMerge()
{
    const auto db = m_db.toStrongRef();
    if (!db) {
        return false;
    }
    if (!db->metadata()->recycleBinEnabled()) {
        const auto answer = MessageBox::question(
            this,
            tr("Recycle bin"),
            tr("This database has the recycle bin turned off, so the copies would be lost for good. Turn it on?"),
            MessageBox::Yes | MessageBox::Cancel,
            MessageBox::Yes);
        if (answer != MessageBox::Yes) {
            return false;
        }
        db->metadata()->setRecycleBinEnabled(true);
    }

    // One copy of the file for each time the report is opened
    const QFileInfo file(db->filePath());
    if (m_backup.isEmpty() && !db->filePath().isEmpty() && file.exists()) {
        const auto path = file.dir().filePath(
            QStringLiteral("%1.before-merge-%2.%3")
                .arg(file.completeBaseName(), Clock::currentDateTime().toString("yyyyMMdd-HHmmss"), file.suffix()));
        if (!QFile::copy(file.absoluteFilePath(), path)) {
            MessageBox::critical(
                this, tr("Backup"), tr("Nothing was merged, because %1 could not be written.").arg(path));
            return false;
        }
        m_backup = path;
    }
    return true;
}

void DuplicatesWidget::finish(int merged, int removed)
{
    refresh();
    auto text = tr("Groups merged: %1. Entries moved to the recycle bin: %2.").arg(merged).arg(removed);
    if (!m_backup.isEmpty()) {
        text += ' ' + tr("Copy of the previous file: %1").arg(QFileInfo(m_backup).fileName());
    }
    m_summary->setText(text);
}

void DuplicatesWidget::mergeAllIdentical()
{
    const auto db = m_db.toStrongRef();
    if (!db) {
        return;
    }
    const auto answer = MessageBox::question(
        this,
        tr("Merge all identical"),
        tr("Merge the identical entries (groups: %1)? One of each is kept, with what the others add. "
           "The rest go to the recycle bin, and a copy of the file is made first.")
            .arg(m_identical),
        MessageBox::Yes | MessageBox::Cancel,
        MessageBox::Yes);
    if (answer != MessageBox::Yes || !prepareToMerge()) {
        return;
    }

    int merged = 0;
    int removed = 0;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const auto& group : DuplicateFinder::find(db->rootGroup())) {
        if (group.kind == DuplicateGroup::Identical) {
            DuplicateFinder::merge(group.entries.first(), group.entries.mid(1));
            ++merged;
            removed += group.entries.size() - 1;
        }
    }
    QApplication::restoreOverrideCursor();
    finish(merged, removed);
}

void DuplicatesWidget::mergeSelected()
{
    auto* chosen = selectedEntry();
    auto entries = entriesOf(selectedGroupItem());
    if (entries.isEmpty()) {
        refresh();
        m_summary->setText(tr("The database changed meanwhile. Check the list again."));
        return;
    }
    if (!prepareToMerge()) {
        return;
    }
    auto* keep = chosen ? chosen : entries.first();
    entries.removeAll(keep);
    DuplicateFinder::merge(keep, entries);
    finish(1, entries.size());
}

void DuplicatesWidget::ignoreSelected()
{
    DuplicateFinder::ignore(entriesOf(selectedGroupItem()));
    refresh();
}

void DuplicatesWidget::offerAfterImport(DatabaseWidget* dbWidget)
{
    // Once the import has finished and its window is gone
    QTimer::singleShot(0, dbWidget, [dbWidget] {
        if (dbWidget->isLocked()) {
            return;
        }
        const auto groups = DuplicateFinder::find(dbWidget->database()->rootGroup());
        if (groups.isEmpty()) {
            return;
        }
        const auto answer =
            MessageBox::question(dbWidget,
                                 tr("Repeated entries"),
                                 tr("This database has repeated entries (groups: %1). Review them now?\n"
                                    "You can also do it later from the reports.")
                                     .arg(groups.size()),
                                 MessageBox::Yes | MessageBox::No,
                                 MessageBox::Yes);
        if (answer != MessageBox::Yes) {
            return;
        }
        dbWidget->switchToDatabaseReports();
        auto* reports = dbWidget->findChild<ReportsDialog*>();
        auto* page = reports ? reports->findChild<DuplicatesWidget*>() : nullptr;
        auto* pages = page ? qobject_cast<QStackedWidget*>(page->parentWidget()) : nullptr;
        auto* categories = reports ? reports->findChild<CategoryListWidget*>() : nullptr;
        if (pages && categories) {
            categories->setCurrentCategory(pages->indexOf(page));
        }
    });
}

void DuplicatesPage::addTo(ReportsDialog* dialog)
{
    const auto page = QSharedPointer<DuplicatesPage>::create();
    dialog->addPage(page);
    QObject::connect(
        page->m_widget, SIGNAL(entryActivated(Entry*)), dialog, SLOT(entryActivationSignalReceived(Entry*)));
}

QString DuplicatesPage::name()
{
    return DuplicatesWidget::tr("Duplicates");
}

QIcon DuplicatesPage::icon()
{
    return icons()->icon("entry-clone");
}

QWidget* DuplicatesPage::createWidget()
{
    return m_widget;
}

void DuplicatesPage::loadSettings(QWidget*, QSharedPointer<Database> db)
{
    m_widget->setDatabase(db);
}

void DuplicatesPage::saveSettings(QWidget*)
{
}
