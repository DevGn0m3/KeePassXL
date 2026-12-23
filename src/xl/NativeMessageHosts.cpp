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
 * KeePassXL's part of NativeMessageInstaller.
 *
 * Browsers find a program by a name fixed in the extension, and only one program
 * can own each name. KeePassXL always registers its own, for its own extension.
 * It also answers to the official KeePassXC-Browser extension, but only while
 * KeePassXC isn't registered there, unless the user prefers KeePassXL.
 */

#include "browser/NativeMessageInstaller.h"

#include "PeerGuard.h"
#include "browser/BrowserSettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>

using namespace BrowserShared;

namespace
{
    const QString OfficialHost = QStringLiteral("org.keepassxc.keepassxc_browser");
    const QString OwnHost = QStringLiteral("org.keepassxl.keepassxl_browser");
    const QString OwnFirefoxExtension = QStringLiteral("keepassxl-browser@keepassxl");
    // Derived from the "key" in the extension's manifest
    const QString OwnChromeExtension = QStringLiteral("chrome-extension://oikgnipjfcgdhnglkkhgmdecaioiobmp/");

    QString ownVersionOf(QString path)
    {
        return path.replace(OfficialHost, OwnHost);
    }

    QString registeredProgram(const QString& manifest)
    {
        QFile file(manifest);
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        return QJsonDocument::fromJson(file.readAll()).object().value("path").toString();
    }
} // namespace

bool NativeMessageInstaller::isOwnHostEnabled(SupportedBrowsers browser) const
{
#ifdef Q_OS_WIN
    QSettings settings(ownVersionOf(getTargetPath(browser)), QSettings::NativeFormat);
    return !settings.value("Default").isNull();
#else
    return QFile::exists(ownVersionOf(getNativeMessagePath(browser)));
#endif
}

void NativeMessageInstaller::setOwnHostEnabled(SupportedBrowsers browser, bool enabled)
{
    const auto path = ownVersionOf(getNativeMessagePath(browser));
#ifdef Q_OS_WIN
    QSettings settings(ownVersionOf(getTargetPath(browser)), QSettings::NativeFormat);
    if (enabled) {
        settings.setValue("Default", path);
    } else {
        settings.remove("Default");
    }
#endif
    if (!enabled) {
        QFile::remove(path);
        return;
    }

    auto manifest = constructFile(browser);
    manifest["name"] = OwnHost;
    manifest["description"] = QStringLiteral("KeePassXL integration with native messaging support");
    if (manifest.contains("allowed_extensions")) {
        manifest["allowed_extensions"] = QJsonArray({OwnFirefoxExtension});
    } else {
        manifest["allowed_origins"] = QJsonArray({OwnChromeExtension});
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(manifest).toJson()) < 0 || !file.commit()) {
        qWarning("Could not write %s", qPrintable(path));
    }
}

bool NativeMessageInstaller::mayUseOfficialHost(SupportedBrowsers browser) const
{
    if (PeerGuard::prefersKeePassXL()) {
        return true;
    }
#ifdef Q_OS_WIN
    QSettings settings(getTargetPath(browser), QSettings::NativeFormat);
    const auto manifest = settings.value("Default").toString();
#else
    const auto manifest = getNativeMessagePath(browser);
#endif
    const auto program = registeredProgram(manifest);
    if (program.isEmpty() || !QFile::exists(program)) {
        return true;
    }
    // Any copy of KeePassXL, also one in another folder
    return QDir::cleanPath(program) == QDir::cleanPath(getProxyPath())
           || QFileInfo(program).fileName().contains("keepassxl", Qt::CaseInsensitive);
}
