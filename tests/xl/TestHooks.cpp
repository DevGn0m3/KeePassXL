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

#include "cli/Command.h"
#include "core/Config.h"
#include "crypto/Crypto.h"
#include "gui/AboutDialog.h"
#include "gui/Application.h"
#include "gui/PasswordGeneratorWidget.h"
#include "gui/PasswordWidget.h"

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>

/**
 * Checks every KPXL-HOOK, the few lines that connect src/xl to upstream's code.
 * If an upstream update drops or breaks one of them, this test fails.
 */
class TestHooks : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        QVERIFY(Crypto::init());
        Config::createConfigFromFile(m_dir.filePath("keepassxc.ini"), {});
    }

    void testCliCommand()
    {
        Commands::setupCommands(false);
        QVERIFY(Commands::getCommand("template"));
        QVERIFY(Commands::getCommand("diceware"));
    }

    void testAboutLinks()
    {
        AboutDialog dialog;
        QString text;
        for (const auto* label : dialog.findChildren<QLabel*>()) {
            text += label->text();
        }
        QVERIFY(text.contains("github.com/DevGn0m3/KeePassXL/issues"));
        QVERIFY(!text.contains("github.com/keepassxreboot/keepassxc/"));
    }

    void testGeneratorTab()
    {
        {
            PasswordGeneratorWidget widget;
            auto* tabs = widget.findChild<QTabWidget*>("tabWidget");
            auto* page = widget.findChild<QWidget*>("templateWidget");
            QVERIFY(tabs);
            QVERIFY(page);
            QCOMPARE(tabs->count(), 3);
            tabs->setCurrentWidget(page);

            auto* edit = page->findChild<QLineEdit*>("editTemplate");
            auto* entropy = widget.findChild<QLabel*>("entropyLabel");
            auto* warning = page->findChild<QLabel*>("labelTemplateWarning");
            auto* generate = widget.findChild<QPushButton*>("buttonGenerate");
            QVERIFY(!widget.getGeneratedPassword().isEmpty());
            QVERIFY(warning->isHidden());

            edit->setText("xl-[Pattern:dddd]");
            QVERIFY(QRegularExpression("^xl-[0-9]{4}$").match(widget.getGeneratedPassword()).hasMatch());
            QVERIFY(entropy->text().contains("13.29"));
            QVERIFY(!warning->isHidden());

            edit->setText("[Pattern:");
            QVERIFY(widget.getGeneratedPassword().isEmpty());
            QVERIFY(!generate->isEnabled());

            edit->setText("xl-[Pattern:dddd]");
            QVERIFY(generate->isEnabled());

            // The original tabs keep working
            tabs->setCurrentIndex(PasswordGeneratorWidget::Diceware);
            QVERIFY(!widget.getGeneratedPassword().startsWith("xl-"));
            tabs->setCurrentIndex(PasswordGeneratorWidget::Password);
            QVERIFY(!widget.getGeneratedPassword().startsWith("xl-"));

            tabs->setCurrentWidget(page);
            widget.saveSettings();
        }
        PasswordGeneratorWidget reopened;
        QVERIFY(reopened.getGeneratedPassword().startsWith("xl-"));
    }
};

int main(int argc, char* argv[])
{
    Application app(argc, argv);
    app.applyTheme();
    TestHooks test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestHooks.moc"
