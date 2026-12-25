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

/**
 * Goes through the program's windows, in Spanish, as someone who opens everything once would.
 * With KPXL_SCREENS=<folder> it saves a picture of each: on Windows, that is the way to see
 * them without having one, because the program hides itself from screen captures.
 */

#include "config-keepassx-tests.h"

#include "core/Config.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/Translator.h"
#include "crypto/Crypto.h"
#include "crypto/kdf/AesKdf.h"
#include "gui/AboutDialog.h"
#include "gui/Application.h"
#include "gui/CategoryListWidget.h"
#include "gui/DatabaseTabWidget.h"
#include "gui/DatabaseWidget.h"
#include "gui/MainWindow.h"
#include "gui/PasswordGeneratorWidget.h"
#include "gui/dbsettings/DatabaseSettingsDialog.h"
#include "gui/reports/ReportsDialog.h"
#include "gui/wizard/NewDatabaseWizard.h"
#include "keys/CompositeKey.h"
#include "keys/PasswordKey.h"
#include "xl/AppearanceDialog.h"
#include "xl/Design.h"

#include <QAbstractButton>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

class TestScreens : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QScopedPointer<MainWindow> m_window;
    DatabaseTabWidget* m_tabs = nullptr;
    QString m_folder;
    int m_count = 0;

    void picture(QWidget* widget, const QString& name)
    {
        QTest::qWait(150);
        QVERIFY2(widget->isVisible(), qPrintable(name));
        ++m_count;
        for (auto* child : widget->findChildren<QWidget*>()) {
            const auto* label = qobject_cast<QLabel*>(child);
            const auto* button = qobject_cast<QAbstractButton*>(child);
            const auto text = label ? label->text() : button ? button->text() : QString();
            if (text.isEmpty() || !child->isVisible() || (label && label->wordWrap()) || qobject_cast<QToolButton*>(child)
                || child->width() >= child->minimumSizeHint().width()) {
                continue;
            }
            qInfo().noquote() << name << "- cut:" << text.left(60) << child->width() << "of"
                              << child->minimumSizeHint().width();
        }
        if (!m_folder.isEmpty()) {
            QVERIFY(widget->grab().save(QDir(m_folder).filePath(name + ".png")));
        }
    }

    // Each page of a window that has a list of them
    void pages(QWidget* dialog, const QString& name)
    {
        auto* categories = dialog->findChild<CategoryListWidget*>();
        auto* stack = dialog->findChild<QStackedWidget*>("stackedWidget");
        QVERIFY(categories && stack);
        const auto count = categories->findChild<QListWidget*>()->count();
        QVERIFY(count > 2);
        for (int i = 0; i < count; ++i) {
            categories->setCurrentCategory(i);
            QTest::qWait(300);
            picture(m_window.data(), QStringLiteral("%1-%2").arg(name).arg(i));
            auto* tabs = stack->currentWidget() ? stack->currentWidget()->findChild<QTabWidget*>() : nullptr;
            for (int tab = 1; tabs && tabs->isVisible() && tab < tabs->count(); ++tab) {
                tabs->setCurrentIndex(tab);
                picture(m_window.data(), QStringLiteral("%1-%2-%3").arg(name).arg(i).arg(tab));
            }
        }
    }

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        Config::createConfigFromFile(m_dir.filePath("config.ini"), m_dir.filePath("local.ini"));
        config()->set(Config::UpdateCheckMessageShown, true);
        config()->set(Config::GUI_CheckForUpdates, false);
        config()->set(Config::GUI_Language, "es");
        config()->set(Config::Security_QuickUnlock, false);
        m_folder = qEnvironmentVariable("KPXL_SCREENS");
        QVERIFY(m_folder.isEmpty() || QDir().mkpath(m_folder));

        auto db = QSharedPointer<Database>::create();
        auto kdf = QSharedPointer<AesKdf>::create();
        kdf->setRounds(1000);
        kdf->randomizeSeed();
        db->setKdf(kdf);
        auto key = QSharedPointer<CompositeKey>::create();
        key->addKey(QSharedPointer<PasswordKey>::create("a"));
        QVERIFY(db->setKey(key));
        auto* folder = new Group();
        folder->setUuid(QUuid::createUuid());
        folder->setName("Trabajo");
        folder->setParent(db->rootGroup());
        const QList<QStringList> logins = {{"Correo", "https://mail.example.com", "ada", "uno"},
                                           {"Correo (Firefox)", "https://mail.example.com/login", "ada", "uno"},
                                           {"Correo viejo", "https://mail.example.com", "ada", "dos"},
                                           {"Banco", "https://bank.example.org", "ada@example.com", "tres"},
                                           {"Un título muy largo, para ver qué pasa con la columna", "", "", ""}};
        for (const auto& login : logins) {
            auto* entry = new Entry();
            entry->setUuid(QUuid::createUuid());
            entry->setTitle(login[0]);
            entry->setUrl(login[1]);
            entry->setUsername(login[2]);
            entry->setPassword(login[3]);
            entry->setGroup(login[0] == "Banco" ? folder : db->rootGroup());
        }
        QVERIFY(db->saveAs(m_dir.filePath("prueba.kdbx")));

        Application::bootstrap();
        Translator::installTranslators("es");
        m_window.reset(new MainWindow());
        m_window->setAllowScreenCapture(true);
        m_window->resize(1100, 760);
        m_window->show();
        m_tabs = m_window->findChild<DatabaseTabWidget*>("tabWidget");
        QVERIFY(m_tabs);
        picture(m_window.data(), "0-welcome");
    }

    void testDatabase()
    {
        const auto path = m_dir.filePath("prueba.kdbx");
        m_tabs->addDatabaseTab(path);
        picture(m_window.data(), "1-unlock");
        auto* widget = m_tabs->currentDatabaseWidget();
        QVERIFY(widget);
        m_tabs->closeCurrentDatabaseTab();
        m_tabs->addDatabaseTab(path, false, "a");
        widget = m_tabs->currentDatabaseWidget();
        QTRY_VERIFY(!widget->isLocked());

        const auto designs = Design::all();
        for (const auto& design : designs) {
            Design::setCurrent(design.id);
            kpxcApp->applyTheme();
            picture(m_window.data(), QStringLiteral("2-main-") + design.id);
        }
        Design::setCurrent(designs.first().id);
        kpxcApp->applyTheme();

        widget->createEntry();
        picture(m_window.data(), "3-entry");
        widget->switchToMainView();

        widget->switchToDatabaseReports();
        pages(widget->findChild<ReportsDialog*>(), "4-reports");
        widget->switchToMainView();

        widget->switchToDatabaseSettings();
        pages(widget->findChild<DatabaseSettingsDialog*>(), "5-database");
        widget->switchToMainView();
    }

    void testSettings()
    {
        QMetaObject::invokeMethod(m_window.data(), "switchToSettings", Q_ARG(bool, true));
        auto* settings = m_window->findChild<QWidget*>("settingsWidget");
        QVERIFY(settings);
        pages(settings, "6-settings");
        QMetaObject::invokeMethod(m_window.data(), "switchToSettings", Q_ARG(bool, false));
    }

    void testDialogs()
    {
        AboutDialog about;
        about.show();
        picture(&about, "7-about");
        AppearanceDialog appearance;
        appearance.show();
        picture(&appearance, "7-appearance");

        PasswordGeneratorWidget generator;
        generator.resize(700, 420);
        generator.show();
        auto* tabs = generator.findChild<QTabWidget*>("tabWidget");
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i) {
            tabs->setCurrentIndex(i);
            picture(&generator, QStringLiteral("7-generator-%1").arg(i));
        }

        NewDatabaseWizard wizard;
        wizard.show();
        picture(&wizard, "8-wizard-0");
        wizard.next();
        picture(&wizard, "8-wizard-1");
        wizard.next();
        picture(&wizard, "8-wizard-2");
        QCOMPARE(wizard.currentId(), 2);
    }

    void cleanupTestCase()
    {
        m_window.reset();
        qInfo() << m_count << "screens";
        QVERIFY(m_count > 40);
    }
};

int main(int argc, char* argv[])
{
    Application app(argc, argv);
    TestScreens test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestScreens.moc"
