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

#ifndef KEEPASSXL_BRANDING_H
#define KEEPASSXL_BRANDING_H

#include "config-keepassx.h"

#ifdef KPXC_FEATURE_BROWSER
#include "xl/HybridChannel.h"
#endif

#include <QBoxLayout>
#include <QLabel>

/**
 * Points upstream's repository links at KeePassXL when a dialog opens. Doing it
 * here keeps the .ui file and its translations identical to upstream.
 */
inline void applyKeePassXLLinks(QWidget* widget)
{
    for (auto* label : widget->findChildren<QLabel*>()) {
        auto text = label->text();
        if (text.contains("github.com/keepassxreboot/keepassxc/")) {
            label->setText(text.replace("github.com/keepassxreboot/keepassxc/", "github.com/DevGn0m3/KeePassXL/"));
        }
    }
}

inline QString basedOnKeePassXC()
{
    return QStringLiteral("<div style=\"font-size: small; font-weight: normal\">%1</div>")
        .arg(QObject::tr("Based on %1 %2").arg(QStringLiteral("KeePassXC"), KEEPASSXC_VERSION));
}

/** Goes before the list of KeePassXC's maintainers, who have no part in this project. */
inline QString keePassXLMaintainers()
{
    return QStringLiteral("<p>KeePassXL: <a href=\"https://github.com/DevGn0m3\">DevGn0m3</a><br>KeePassXC:</p>");
}

/**
 * What this build does against quantum computers. It says so too if it does nothing,
 * because the browser channel depends on the version of Botan.
 */
inline QString postQuantumText()
{
    auto channel = QObject::tr("Browser channel: not available in this build.");
#ifdef KPXC_FEATURE_BROWSER
    if (HybridChannel::isAvailable()) {
        channel = QObject::tr("Browser channel: X25519 + ML-KEM-1024 (FIPS 203), with the KeePassXL-Browser extension.");
    }
#endif
    const auto database = QObject::tr("Database: 256-bit symmetric encryption, which quantum computers aren't expected to "
                                      "break if the master password is strong.");
    return QStringLiteral("<b>%1</b><ul style=\"margin: 0; margin-left: 14px; -qt-list-indent: 0\"><li>%2</li><li>%3</li></ul>")
        .arg(QObject::tr("Post-quantum cryptography"), channel.toHtmlEscaped(), database.toHtmlEscaped());
}

/** KeePassXL's part of the About dialog: its own site, and the text above under it. */
inline void describeKeePassXL(QLabel* website, QBoxLayout* layout)
{
    const auto address = QStringLiteral("https://github.com/DevGn0m3/KeePassXL");
    website->setText(QStringLiteral("%1 <a href=\"%2\">%2</a>").arg(QObject::tr("Website:"), address));
    auto* label = new QLabel(postQuantumText(), website->parentWidget());
    label->setObjectName("postQuantumLabel");
    label->setWordWrap(true);
    layout->insertWidget(2, label); // after the site and where to report bugs
}

#endif // KEEPASSXL_BRANDING_H
