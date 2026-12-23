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

#include "ImportSettings.h"

#include "core/Config.h"

#include <QDir>
#include <QFileInfo>

bool importSettingsFolder(const QString& source, const QString& target)
{
    const QDir from(source);
    const QDir to(target);
    const QStringList settings = {"keepassxc*.ini"};
    if (!from.exists() || !to.entryList({"keepassxl*.ini"}, QDir::Files).isEmpty()) {
        return false;
    }

    bool copied = false;
    for (const auto& name : from.entryList(settings, QDir::Files)) {
        QDir().mkpath(target);
        copied |= QFile::copy(from.filePath(name), to.filePath(QString(name).replace("keepassxc", "keepassxl")));
    }
    if (from.exists("wordlists") && to.mkpath("wordlists")) {
        const QDir lists(from.filePath("wordlists"));
        for (const auto& name : lists.entryList(QDir::Files)) {
            QFile::copy(lists.filePath(name), to.filePath("wordlists/" + name));
        }
    }
    return copied;
}

void importKeePassXCSettings()
{
    if (Config::isPortable() || qEnvironmentVariableIsSet("KPXC_CONFIG")
        || qEnvironmentVariableIsSet("KPXC_CONFIG_LOCAL")) {
        return;
    }
    const auto files = Config::defaultConfigFiles();
    for (const auto& file : {files.first, files.second}) {
        const auto target = QFileInfo(QDir::fromNativeSeparators(file)).absolutePath();
        const QFileInfo folder(target);
        auto name = folder.fileName(); // KeePassXL or keepassxl, depending on the platform
        importSettingsFolder(folder.dir().filePath(name.replace("XL", "XC").replace("xl", "xc")), target);
    }
}
