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

#ifndef KEEPASSXL_APPEARANCEDIALOG_H
#define KEEPASSXL_APPEARANCEDIALOG_H

#include <QDialog>

class QComboBox;
class QLabel;
class QListWidget;
class QMenu;

/**
 * Choose the design, the typefaces and the icons. The whole program changes at once,
 * so it is its own preview, and goes back if the dialog is cancelled.
 */
class AppearanceDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AppearanceDialog(QWidget* parent = nullptr);

    /// Add the dialog to the menu of the main window
    static void addTo(QMenu* menu, QWidget* parent);

public slots:
    void reject() override;

private:
    void apply();
    void markTheme() const;
    void addFont();
    void fillFonts();
    void fillStyles();
    void chooseIconFolder();
    void installIcons();

    QListWidget* const m_designs;
    QComboBox* const m_theme;
    QComboBox* const m_font;
    QComboBox* const m_monoFont;
    QComboBox* const m_style;
    QLabel* const m_iconInfo;
    QLabel* const m_sample;
    QString m_iconFolder;

    // To go back
    const QString m_oldDesign;
    const QString m_oldTheme;
    const QString m_oldFont;
    const QString m_oldMonoFont;
    const QString m_oldIconFolder;
    const QString m_oldStyle;
};

#endif // KEEPASSXL_APPEARANCEDIALOG_H
