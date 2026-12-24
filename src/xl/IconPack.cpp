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

#include "IconPack.h"

#include "Design.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QSaveFile>
#include <QSvgRenderer>

namespace
{
    const QString FolderKey = QStringLiteral("Appearance/IconFolder");
    const QString StyleKey = QStringLiteral("Appearance/IconStyle");
    constexpr int MaxIconSize = 128 * 1024;

    // Each of KeePassXL's icons, and the names it may have in a collection, the best first.
    // The names are Font Awesome's, with simple ones at the end for its smaller styles.
    const QHash<QString, QString>& candidates()
    {
        static const QHash<QString, QString> table = {
            {"application-exit", "arrow-right-from-bracket sign-out power-off"},
            {"arrow-collapse-down", "arrow-down-to-line arrow-down"},
            {"attributes-copy", "list-ul list"},
            {"auto-type", "keyboard"},
            {"bugreport", "bug"},
            {"chevron-double-down", "chevrons-down angles-down angle-down"},
            {"chevron-double-right", "chevrons-right angles-right angle-right"},
            {"clipboard-text", "clipboard-list clipboard"},
            {"configure", "gear cog sliders"},
            {"csv", "file-csv file"},
            {"database-change-key", "key"},
            {"database-lock", "lock"},
            {"database-lock-all", "lock-keyhole lock"},
            {"database-merge", "code-merge merge layer-group"},
            {"database-search", "magnifying-glass search"},
            {"database-settings", "database sliders"},
            {"dialog-close", "xmark times"},
            {"dialog-ok", "check"},
            {"document-close", "file-xmark xmark"},
            {"document-edit", "file-pen pencil"},
            {"document-export", "file-export arrow-up-from-bracket"},
            {"document-import", "file-import arrow-down-to-bracket"},
            {"document-new", "file-circle-plus file-plus file"},
            {"document-open", "folder-open folder"},
            {"document-open-recent", "clock-rotate-left clock"},
            {"document-properties", "file-lines file"},
            {"document-save", "floppy-disk save"},
            {"document-save-as", "floppy-disk-pen floppy-disk"},
            {"document-save-copy", "floppy-disks copy clone"},
            {"donate", "heart"},
            {"edit-clear-locationbar-ltr", "delete-right circle-xmark xmark"},
            {"edit-clear-locationbar-rtl", "delete-left circle-xmark xmark"},
            {"entry-clone", "clone copy"},
            {"entry-delete", "trash-can trash"},
            {"entry-edit", "pen-to-square pencil"},
            {"entry-expire", "calendar-xmark hourglass-end hourglass"},
            {"entry-new", "circle-plus plus"},
            {"entry-restore", "trash-arrow-up arrow-rotate-left"},
            {"favicon-download", "cloud-arrow-down arrow-down-to-bracket"},
            {"fingerprint", "fingerprint"},
            {"getting-started", "book-open book"},
            {"group-clone", "folders clone"},
            {"group-delete", "folder-xmark folder-minus trash"},
            {"group-edit", "folder-gear pencil"},
            {"group-empty-trash", "trash-can-xmark trash"},
            {"group-new", "folder-plus folder"},
            {"hammer-wrench", "screwdriver-wrench wrench"},
            {"health", "heart-pulse heart"},
            {"help-about", "circle-info info-circle"},
            {"hibp", "user-secret shield-exclamation shield"},
            {"internet-web-browser", "globe"},
            {"keyboard-shortcuts", "command keyboard"},
            {"label", "tag"},
            {"lock", "lock"},
            {"lock-open", "lock-open"},
            {"lock-open-alert", "lock-open"},
            {"lock-question", "circle-question question"},
            {"message-close", "xmark times"},
            {"move-down", "arrow-down"},
            {"move-up", "arrow-up"},
            {"object-locked", "lock"},
            {"object-unlocked", "lock-open"},
            {"paperclip", "paperclip"},
            {"passkey", "user-key key"},
            {"password-copy", "key"},
            {"password-generator", "dice wand-magic-sparkles"},
            {"password-show-off", "eye-slash"},
            {"password-show-on", "eye"},
            {"preferences-desktop-icons", "icons image"},
            {"preferences-other", "sliders gear"},
            {"preferences-system-network-sharing", "share-nodes"},
            {"qrcode", "qrcode"},
            {"refresh", "arrows-rotate refresh"},
            {"remote-sync", "cloud-arrow-up arrows-rotate"},
            {"reports", "chart-column chart-bar"},
            {"reports-exclude", "eye-slash"},
            {"security-high", "shield-check shield"},
            {"sort-alphabetical-ascending", "arrow-down-a-z arrow-down-wide-short"},
            {"sort-alphabetical-descending", "arrow-down-z-a arrow-up-wide-short"},
            {"statistics", "chart-line chart-pie"},
            {"system-help", "circle-question question"},
            {"system-search", "magnifying-glass search"},
            {"system-software-update", "cloud-arrow-down arrow-down-to-bracket"},
            {"tag", "tag"},
            {"tag-multiple", "tags tag"},
            {"tag-search", "magnifying-glass search"},
            {"totp", "timer stopwatch clock"},
            {"totp-copy", "timer stopwatch clock"},
            {"totp-copy-password", "timer stopwatch clock"},
            {"totp-edit", "timer stopwatch clock"},
            {"totp-invalid", "triangle-exclamation"},
            {"trash", "trash-can trash"},
            {"url-copy", "globe link"},
            {"user-guide", "book"},
            {"username-copy", "user"},
            {"utilities-terminal", "terminal square-terminal code"},
            {"view-history", "clock-rotate-left clock"},
            {"web", "globe"},
            {"yubikey-refresh", "arrows-rotate refresh"},
        };
        return table;
    }

    QString installedPath(const QString& name = {})
    {
        return Design::settingsPath(QStringLiteral("icons/")) + name + (name.isEmpty() ? "" : ".svg");
    }

    // The folder with the styles. Font Awesome's "full" files all have the same size.
    QString stylesFolder(const QString& folder)
    {
        for (const auto* name : {"svgs-full", "svgs"}) {
            const auto path = folder + '/' + name;
            if (QFileInfo(path).isDir()) {
                return path;
            }
        }
        return folder;
    }

    // Where to look for what a small style doesn't have: something of a similar weight
    QStringList searchFolders(const QString& root, const QString& style)
    {
        const auto weight = style.contains("thin")    ? QStringLiteral("thin")
                            : style.contains("light") ? QStringLiteral("light")
                            : style.contains("solid") ? QStringLiteral("solid")
                                                      : QStringLiteral("regular");
        QStringList folders{style};
        if (style.contains(QLatin1String("duo"))) {
            folders << (weight == QLatin1String("solid") ? QStringLiteral("duotone") : "duotone-" + weight);
        }
        folders << weight;
        QStringList paths;
        for (const auto& folder : folders) {
            paths << root + '/' + folder + '/';
        }
        return paths;
    }

    QByteArray readIcon(const QString& path)
    {
        QFile file(path);
        if (file.size() > MaxIconSize || !file.open(QIODevice::ReadOnly)) {
            return {};
        }
        auto svg = file.readAll();
        // No icon needs these, and a file could use them to waste memory
        if (svg.contains("<!ENTITY") || svg.contains("<!DOCTYPE") || svg.contains("<image")) {
            return {};
        }
        svg.replace("currentColor", "#000000"); // it is colored later
        return QSvgRenderer(svg).isValid() ? svg : QByteArray();
    }

    QHash<QString, QSharedPointer<QSvgRenderer>> s_icons;

    QSvgRenderer* installedIcon(const QString& name)
    {
        auto found = s_icons.constFind(name);
        if (found == s_icons.constEnd()) {
            QSharedPointer<QSvgRenderer> renderer;
            const auto svg = readIcon(installedPath(name));
            if (!svg.isEmpty()) {
                renderer.reset(new QSvgRenderer(svg));
                renderer->setAspectRatioMode(Qt::KeepAspectRatio);
            }
            found = s_icons.insert(name, renderer);
        }
        return found->data();
    }

    class PackIconEngine : public QIconEngine
    {
    public:
        PackIconEngine(QString name, QIcon original)
            : m_name(std::move(name))
            , m_original(std::move(original))
        {
        }

        void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
        {
            if (auto* icon = installedIcon(m_name)) {
                icon->render(painter, QRectF(rect));
            } else {
                m_original.paint(painter, rect, Qt::AlignCenter, mode, state);
            }
        }

        QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
        {
            QPixmap pixmap(size);
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            paint(&painter, {{0, 0}, size}, mode, state);
            return pixmap;
        }

        QIconEngine* clone() const override
        {
            return new PackIconEngine(m_name, m_original);
        }

    private:
        const QString m_name;
        const QIcon m_original;
    };
} // namespace

QStringList IconPack::styles(const QString& folder)
{
    QStringList styles;
    if (folder.isEmpty()) {
        return styles;
    }
    const QDir root(stylesFolder(folder));
    for (const auto& name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        // Brands have no icon for "save"
        if (name != QLatin1String("brands") && !QDir(root.filePath(name)).entryList({"*.svg"}, QDir::Files).isEmpty()) {
            styles << name;
        }
    }
    // Or the icons themselves
    if (styles.isEmpty() && !root.entryList({"*.svg"}, QDir::Files).isEmpty()) {
        styles << QStringLiteral(".");
    }
    return styles;
}

IconPack::Result IconPack::install(const QString& folder, const QString& style)
{
    Result result;
    result.total = candidates().size();
    const auto folders = searchFolders(stylesFolder(folder), style);

    QHash<QString, QByteArray> icons;
    for (auto it = candidates().cbegin(); it != candidates().cend(); ++it) {
        QByteArray svg;
        const auto names = it.value().split(' ');
        // A simpler icon of the same style is better than the exact one of another
        for (const auto& path : folders) {
            for (const auto& name : names) {
                if (svg.isEmpty() && QFile::exists(path + name + ".svg")) {
                    svg = readIcon(path + name + ".svg");
                }
            }
        }
        if (!svg.isEmpty()) {
            icons[it.key()] = svg;
        }
    }
    if (icons.isEmpty()) {
        return result;
    }

    remove();
    QDir().mkpath(installedPath());
    for (auto it = icons.cbegin(); it != icons.cend(); ++it) {
        QSaveFile file(installedPath(it.key()));
        if (file.open(QIODevice::WriteOnly) && file.write(it.value()) == it.value().size() && file.commit()) {
            ++result.used;
        }
    }
    s_icons.clear();
    Design::setSetting(FolderKey, folder);
    Design::setSetting(StyleKey, style);
    return result;
}

void IconPack::remove()
{
    // Only what install() writes
    for (const auto& name : candidates().keys()) {
        QFile::remove(installedPath(name));
    }
    QDir().rmdir(installedPath());
    Design::setSetting(StyleKey, {});
    s_icons.clear();
}

bool IconPack::isInstalled()
{
    return !style().isEmpty();
}

QString IconPack::folder()
{
    return Design::setting(FolderKey).toString();
}

QString IconPack::style()
{
    return Design::setting(StyleKey).toString();
}

QIcon IconPack::wrap(const QString& name, const QIcon& original)
{
    return candidates().contains(name) ? QIcon(new PackIconEngine(name, original)) : original;
}

QStringList IconPack::names()
{
    return candidates().keys();
}
