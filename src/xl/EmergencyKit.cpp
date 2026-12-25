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

#include "EmergencyKit.h"

#include "StrongKdf.h"
#include "core/Database.h"
#include "core/Metadata.h"
#include "gui/FileDialog.h"
#include "gui/MessageBox.h"
#include "keys/ChallengeResponseKey.h"
#include "keys/CompositeKey.h"
#include "keys/FileKey.h"
#include "keys/PasswordKey.h"

#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QPdfWriter>
#include <QTextDocument>
#include <QUrl>

namespace
{
    const QString Site = QStringLiteral("https://github.com/DevGn0m3/KeePassXL/releases");

    QString row(const QString& name, const QString& value)
    {
        return QStringLiteral("<tr><td width=\"32%\"><b>%1</b></td><td>%2</td></tr>")
            .arg(name.toHtmlEscaped(), value.toHtmlEscaped());
    }

    // Boxes to write by hand
    QString space(const QString& name, int lines)
    {
        return QStringLiteral("<tr><td width=\"32%\"><b>%1</b></td><td>%2</td></tr>")
            .arg(name.toHtmlEscaped(), QStringLiteral("<br>").repeated(lines) + QStringLiteral("&nbsp;"));
    }
} // namespace

QString EmergencyKit::html(const Database& db)
{
    const auto key = db.key();
    const bool password = key && key->getKey(PasswordKey::UUID);
    const bool fileKey = key && key->getKey(FileKey::UUID);
    const bool hardware = key && !key->challengeResponseKeys().isEmpty();
    const QFileInfo file(db.filePath());
    const auto name = db.metadata()->name().isEmpty() ? file.completeBaseName() : db.metadata()->name();
    const auto table = QStringLiteral("<table width=\"100%\" border=\"1\" cellspacing=\"0\" cellpadding=\"7\" "
                                      "style=\"border-style: solid; border-color: #888\">");

    auto html = QStringLiteral("<h1>%1</h1><p>%2</p>")
                    .arg(tr("Emergency kit").toHtmlEscaped(),
                         tr("With this page, whoever you trust can open your passwords if you can't. Print it, complete "
                            "it by hand and keep it in a safe place, as you would with a deed or a passport.")
                             .toHtmlEscaped());

    html += QStringLiteral("<h2>%1</h2>").arg(tr("1. The database").toHtmlEscaped()) + table;
    html += row(tr("Name"), name);
    html += row(tr("File"), file.fileName().isEmpty() ? QStringLiteral("—") : QDir::toNativeSeparators(db.filePath()));
    html += space(tr("Where there are copies (cloud, disk, person)"), 2);
    html += QStringLiteral("</table>");

    html += QStringLiteral("<h2>%1</h2>").arg(tr("2. What opens it").toHtmlEscaped()) + table;
    if (password) {
        html += space(tr("Master password, with capitals, spaces and signs"), 3);
    }
    if (fileKey) {
        html += space(tr("Name of the key file, and where it is: it can't be opened without it"), 2);
    }
    if (hardware) {
        html += space(tr("Where the hardware key is: it can't be opened without it"), 1);
    }
    html += QStringLiteral("</table>");

    QStringList steps = {
        tr("Install KeePassXL from %1. KeePassXC and other programs that open KDBX files also work.").arg(Site),
        tr("Choose \"Open database\" and find the file, or one of its copies."),
        fileKey || hardware ? tr("Write the master password and add what else is listed in part 2.")
                            : tr("Write the master password."),
    };
    if (db.kdf() && StrongKdf::memory(*db.kdf()) > StrongKdf::Phones) {
        steps << tr("If it fails on a phone, use a computer: opening it needs %1 MiB of memory.")
                     .arg(StrongKdf::memory(*db.kdf()));
    }
    html += QStringLiteral("<h2>%1</h2><ol>").arg(tr("3. How to open it").toHtmlEscaped());
    for (const auto& step : asConst(steps)) {
        html += QStringLiteral("<li>%1</li>").arg(step.toHtmlEscaped());
    }
    html += QStringLiteral("</ol><p>%1</p><p style=\"color: #666\">%2</p>")
                .arg(tr("Once completed, whoever has this page and the file can read everything. Don't take a photo of it "
                        "or scan it. If you change the password or the key file, make a new page and destroy this one.")
                         .toHtmlEscaped(),
                     tr("Made with KeePassXL on %1")
                         .arg(QLocale().toString(QDate::currentDate(), QLocale::ShortFormat))
                         .toHtmlEscaped());
    return html;
}

bool EmergencyKit::savePdf(const Database& db, const QString& path)
{
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4)); // also fits in Letter with these margins
    writer.setPageMargins(QMarginsF(20, 22, 20, 22), QPageLayout::Millimeter);
    writer.setTitle(tr("Emergency kit"));
    writer.setResolution(96);

    QTextDocument document;
    document.setDefaultStyleSheet(QStringLiteral("h1 { color: #0b7a57; } h2 { margin-top: 16px; }"));
    QFont font(QStringLiteral("Inter"), 10);
    font.setStyleHint(QFont::SansSerif);
    document.setDefaultFont(font);
    document.setHtml(QStringLiteral("<div style=\"color: #111\">%1</div>").arg(html(db)));
    document.setPageSize(writer.pageLayout().paintRectPixels(writer.resolution()).size());
    document.print(&writer);
    return QFileInfo(path).size() > 0;
}

void EmergencyKit::offer(const Database& db, QWidget* parent)
{
    const QFileInfo file(db.filePath());
    const auto name = tr("Emergency kit") + QStringLiteral(" - %1.pdf").arg(file.completeBaseName());
    const auto path = fileDialog()->getSaveFileName(
        parent, tr("Save the emergency kit"), QDir::home().filePath(name), QStringLiteral("PDF (*.pdf)"));
    if (path.isEmpty()) {
        return;
    }
    if (!savePdf(db, path)) {
        MessageBox::critical(parent, tr("Emergency kit"), tr("%1 could not be written.").arg(path));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
