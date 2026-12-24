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

#include "AppearanceDialog.h"

#include "Design.h"
#include "IconPack.h"
#include "core/Config.h"
#include "gui/Application.h"
#include "gui/FileDialog.h"
#include "gui/Font.h"
#include "gui/MessageBox.h"

#include <QAction>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
    // A small window with the colors and corners of a design, half dark and half light
    QPixmap swatch(const Design& design, qreal scale)
    {
        const QSize size(92, 56);
        QPixmap pixmap(size * scale);
        pixmap.setDevicePixelRatio(scale);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);

        const QRectF frame(1, 1, size.width() - 2, size.height() - 2);
        QPainterPath outline;
        outline.addRoundedRect(frame, design.radius * 0.7, design.radius * 0.7);
        painter.setClipPath(outline);
        for (const auto isDark : {true, false}) {
            const auto& c = isDark ? design.dark : design.light;
            const QRectF half(isDark ? 0 : size.width() / 2, 0, size.width() / 2, size.height());
            painter.fillRect(half, QColor(c.window));
            const auto x = half.x() + 7;
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(c.accent));
            painter.drawRoundedRect(QRectF(x, 9, 20, 9), design.radius * 0.35, design.radius * 0.35);
            painter.setBrush(QColor(c.selection));
            painter.drawRect(QRectF(half.x(), 25, half.width(), 10));
            painter.setBrush(QColor(c.text));
            painter.drawRect(QRectF(x, 29, 24, 2));
            painter.setBrush(QColor(c.textMuted));
            painter.drawRect(QRectF(x, 41, 17, 2));
        }
        painter.setClipping(false);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(128, 128, 128, 140), 1));
        painter.drawPath(outline);
        return pixmap;
    }

    void select(QComboBox* box, const QString& data)
    {
        box->setCurrentIndex(qMax(0, box->findData(data)));
    }
} // namespace

AppearanceDialog::AppearanceDialog(QWidget* parent)
    : QDialog(parent)
    , m_designs(new QListWidget(this))
    , m_theme(new QComboBox(this))
    , m_font(new QComboBox(this))
    , m_monoFont(new QComboBox(this))
    , m_style(new QComboBox(this))
    , m_iconInfo(new QLabel(this))
    , m_sample(new QLabel(QStringLiteral("0O 1lI 5S 8B {}[]"), this))
    , m_iconFolder(IconPack::folder())
    , m_oldDesign(QString::fromLatin1(Design::current().id))
    , m_oldTheme(config()->get(Config::GUI_ApplicationTheme).toString())
    , m_oldFont(Design::fontFamily())
    , m_oldMonoFont(Design::monoFamily())
    , m_oldIconFolder(IconPack::folder())
    , m_oldStyle(IconPack::style())
{
    setWindowTitle(tr("Appearance"));
    setObjectName("appearanceDialog");
    setAttribute(Qt::WA_DeleteOnClose);

    m_designs->setObjectName("designs");
    m_designs->setIconSize({92, 56});
    m_designs->setMinimumSize(400, 430);
    m_designs->setWordWrap(true);
    m_designs->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (const auto& design : Design::all()) {
        auto* item = new QListWidgetItem(QIcon(swatch(design, devicePixelRatioF())),
                                         tr(design.name) + '\n' + tr(design.description),
                                         m_designs);
        item->setData(Qt::UserRole, QString::fromLatin1(design.id));
        if (m_oldDesign == QLatin1String(design.id)) {
            m_designs->setCurrentItem(item);
        }
    }

    m_theme->setObjectName("theme");
    m_theme->addItem(tr("Same as the system"), "auto");
    m_theme->addItem(tr("Light"), "light");
    m_theme->addItem(tr("Dark"), "dark");
    select(m_theme, m_oldTheme);

    m_font->setObjectName("font");
    m_monoFont->setObjectName("monoFont");
    m_font->setMaxVisibleItems(16);
    m_monoFont->setMaxVisibleItems(16);
    fillFonts();
    auto* addFontButton = new QPushButton(tr("Add a font file…"), this);
    addFontButton->setAutoDefault(false);
    addFontButton->setToolTip(tr("Any TTF or OTF file. It is only used by KeePassXL."));

    m_style->setObjectName("iconStyle");
    m_iconInfo->setObjectName("iconInfo");
    m_iconInfo->setWordWrap(true);
    m_iconInfo->setTextFormat(Qt::PlainText);
    auto* folderButton = new QPushButton(tr("Choose a folder…"), this);
    folderButton->setAutoDefault(false);
    folderButton->setToolTip(tr("For example, the folder of Font Awesome, with \"svgs\" inside"));
    fillStyles();

    auto* general = new QFormLayout();
    general->addRow(tr("Theme:"), m_theme);
    auto* fonts = new QGroupBox(tr("Typefaces"), this);
    auto* fontsForm = new QFormLayout(fonts);
    fontsForm->addRow(tr("Interface:"), m_font);
    fontsForm->addRow(tr("Passwords:"), m_monoFont);
    fontsForm->addRow(QString(), m_sample);
    fontsForm->addRow(QString(), addFontButton);
    auto* icons = new QGroupBox(tr("Icons"), this);
    auto* iconsForm = new QFormLayout(icons);
    iconsForm->addRow(tr("Style:"), m_style);
    iconsForm->addRow(QString(), folderButton);
    iconsForm->addRow(m_iconInfo);

    auto* options = new QVBoxLayout();
    options->addLayout(general);
    options->addWidget(fonts);
    options->addWidget(icons);
    options->addStretch();
    auto* columns = new QHBoxLayout();
    columns->addWidget(m_designs, 1);
    columns->addLayout(options, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto* layout = new QVBoxLayout(this);
    layout->addLayout(columns);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &AppearanceDialog::reject);
    connect(m_designs, &QListWidget::currentItemChanged, this, &AppearanceDialog::apply);
    connect(m_theme, &QComboBox::activated, this, &AppearanceDialog::apply);
    connect(m_font, &QComboBox::activated, this, &AppearanceDialog::apply);
    connect(m_monoFont, &QComboBox::activated, this, &AppearanceDialog::apply);
    connect(addFontButton, &QPushButton::clicked, this, &AppearanceDialog::addFont);
    connect(folderButton, &QPushButton::clicked, this, &AppearanceDialog::chooseIconFolder);
    connect(m_style, &QComboBox::activated, this, &AppearanceDialog::installIcons);
    m_sample->setFont(Font::fixedFont());
}

void AppearanceDialog::addTo(QMenu* menu, QWidget* parent)
{
    auto* action = new QAction(tr("Appearance…"), parent);
    action->setObjectName("actionAppearance");
    menu->insertAction(menu->actions().value(0), action);
    connect(action, &QAction::triggered, parent, [parent] {
        if (config()->get(Config::GUI_ApplicationTheme).toString() == QLatin1String("classic")) {
            // Upstream needs a restart to leave this one, which does without any style
            MessageBox::information(
                parent, tr("Appearance"), tr("Choose another theme than \"Classic\" first, in the View menu."));
            return;
        }
        (new AppearanceDialog(parent))->open();
    });
}

void AppearanceDialog::fillFonts()
{
    const auto fill = [](QComboBox* box, const QString& current, bool onlyFixed) {
        box->clear();
        if (onlyFixed) {
            box->addItem(tr("The usual one"), QString());
        } else {
            box->addItem(tr("The one of the design"), QString());
            box->addItem(tr("The one of the system"), Design::SystemFont);
        }
        box->insertSeparator(box->count());
        for (const auto& family : QFontDatabase::families()) {
            if (!QFontDatabase::isPrivateFamily(family) && !family.startsWith('@')
                && (!onlyFixed || QFontDatabase::isFixedPitch(family))
                && QFontDatabase::writingSystems(family).contains(QFontDatabase::Latin)) {
                box->addItem(family, family);
            }
        }
        select(box, current);
    };
    fill(m_font, Design::fontFamily(), false);
    fill(m_monoFont, Design::monoFamily(), true);
}

void AppearanceDialog::fillStyles()
{
    m_style->clear();
    m_style->addItem(tr("KeePassXL's icons"), QString());
    for (const auto& style : IconPack::styles(m_iconFolder)) {
        m_style->addItem(style == QLatin1String(".") ? tr("The ones in the folder") : style, style);
    }
    const auto style = IconPack::style();
    if (!style.isEmpty() && m_style->findData(style) < 0) {
        // The collection isn't there anymore, but its icons were copied
        m_style->addItem(style, style);
    }
    select(m_style, style);
    m_iconInfo->setText(
        m_style->count() > 1
            ? tr("Only the icons that are used are copied to your settings, and never leave this computer.")
            : tr("You can use the icons of a collection that you have, such as Font Awesome Pro."));
}

void AppearanceDialog::apply()
{
    if (const auto* item = m_designs->currentItem()) {
        Design::setCurrent(item->data(Qt::UserRole).toString());
    }
    config()->set(Config::GUI_ApplicationTheme, m_theme->currentData());
    Design::setFontFamily(m_font->currentData().toString());
    Design::setMonoFamily(m_monoFont->currentData().toString());
    kpxcApp->applyTheme();
    m_sample->setFont(Font::fixedFont());
    markTheme();
}

// The menu has this choice too
void AppearanceDialog::markTheme() const
{
    const auto theme = config()->get(Config::GUI_ApplicationTheme).toString();
    for (const auto* name : {"actionThemeAuto", "actionThemeLight", "actionThemeDark"}) {
        auto* action = parent() ? parent()->findChild<QAction*>(name) : nullptr;
        if (action && action->data() == theme) {
            action->setChecked(true);
        }
    }
}

void AppearanceDialog::addFont()
{
    const auto path = fileDialog()->getOpenFileName(
        this, tr("Add a font file"), {}, QStringLiteral("%1 (*.ttf *.otf *.ttc)").arg(tr("Fonts")));
    if (path.isEmpty()) {
        return;
    }
    const auto families = Design::addFontFile(path);
    if (families.isEmpty()) {
        MessageBox::warning(this, tr("Add a font file"), tr("This file is not a font that can be used."));
        return;
    }
    fillFonts();
    select(QFontDatabase::isFixedPitch(families.first()) ? m_monoFont : m_font, families.first());
    apply();
}

void AppearanceDialog::chooseIconFolder()
{
    const auto folder = fileDialog()->getExistingDirectory(this, tr("Folder of the icons"), m_iconFolder);
    if (folder.isEmpty()) {
        return;
    }
    const auto styles = IconPack::styles(folder);
    if (styles.isEmpty()) {
        MessageBox::warning(this, tr("Icons"), tr("There are no SVG icons in this folder."));
        return;
    }
    m_iconFolder = folder;
    fillStyles();
    select(m_style, styles.contains("regular") ? QStringLiteral("regular") : styles.first());
    installIcons();
}

void AppearanceDialog::installIcons()
{
    const auto style = m_style->currentData().toString();
    if (style.isEmpty()) {
        IconPack::remove();
        m_iconInfo->clear();
    } else if (style != IconPack::style() || m_iconFolder != IconPack::folder()) {
        const auto result = IconPack::install(m_iconFolder, style);
        m_iconInfo->setText(result.used ? tr("Icons replaced: %1 of %2").arg(result.used).arg(result.total)
                                        : tr("This style has none of the icons that are needed."));
        if (!result.used) {
            select(m_style, IconPack::style());
        }
    }
    kpxcApp->applyTheme();
}

void AppearanceDialog::reject()
{
    if (m_oldStyle != IconPack::style() || m_oldIconFolder != IconPack::folder()) {
        if (m_oldStyle.isEmpty()) {
            IconPack::remove();
        } else {
            IconPack::install(m_oldIconFolder, m_oldStyle);
        }
    }
    Design::setCurrent(m_oldDesign);
    Design::setFontFamily(m_oldFont);
    Design::setMonoFamily(m_oldMonoFont);
    config()->set(Config::GUI_ApplicationTheme, m_oldTheme);
    kpxcApp->applyTheme();
    markTheme();
    QDialog::reject();
}
