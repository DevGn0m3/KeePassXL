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

#include "PeerIdentity.h"

#include "config-keepassx.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocalSocket>

#if defined(Q_OS_LINUX)
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#undef NOMINMAX
#define NOMINMAX
// clang-format off
#include <windows.h>
#include <softpub.h>
#include <tlhelp32.h>
#include <wincrypt.h>
#include <wintrust.h>
// clang-format on
#ifdef Q_CC_MSVC
#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")
#endif
#endif

namespace
{
    QString hashOf(const QString& path)
    {
        QFile file(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) {
            return {};
        }
        return QString::fromLatin1(hash.result().toHex());
    }

#if defined(Q_OS_LINUX)
    // The file and every directory above it belong to root, and nobody else can write to them
    bool isProtected(const QString& path)
    {
        for (auto current = path;; current = QFileInfo(current).path()) {
            struct stat info;
            if (lstat(QFile::encodeName(current).constData(), &info) != 0 || info.st_uid != 0
                || (info.st_mode & (S_IWGRP | S_IWOTH)) || S_ISLNK(info.st_mode)) {
                return false;
            }
            if (current == QLatin1String("/")) {
                return true;
            }
        }
    }

    bool isSameFile(const QString& a, const QString& b)
    {
        struct stat first;
        struct stat second;
        return stat(QFile::encodeName(a).constData(), &first) == 0
               && stat(QFile::encodeName(b).constData(), &second) == 0 && first.st_dev == second.st_dev
               && first.st_ino == second.st_ino;
    }

    qint64 parentOf(qint64 pid)
    {
        QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!file.open(QIODevice::ReadOnly)) {
            return 0;
        }
        // The process name, in parentheses, may itself contain spaces and parentheses
        const auto data = file.readAll();
        return data.mid(data.lastIndexOf(')') + 2).split(' ').value(1).toLongLong();
    }

    void identify(const QLocalSocket* socket, const QString& expectedProxy, PeerIdentity& peer)
    {
        struct ucred credentials;
        socklen_t length = sizeof(credentials);
        if (getsockopt(static_cast<int>(socket->socketDescriptor()), SOL_SOCKET, SO_PEERCRED, &credentials, &length)
                != 0
            || credentials.uid != getuid() || credentials.pid <= 0) {
            return;
        }

        const auto exe = QStringLiteral("/proc/%1/exe");
        const auto proxy = exe.arg(credentials.pid);
        peer.proxyPath = QFile::symLinkTarget(proxy);
        // Compares files instead of names: a sandbox can show any path it wants
        peer.genuineProxy = isSameFile(proxy, expectedProxy);
#ifdef KEEPASSXC_DIST_APPIMAGE
        // Each run of an AppImage mounts it somewhere else, so compare with our own copy instead
        const auto bundled = hashOf(QCoreApplication::applicationDirPath() + "/keepassxl-proxy");
        peer.genuineProxy |= !bundled.isEmpty() && hashOf(proxy) == bundled;
#endif

        const auto parent = parentOf(credentials.pid);
        if (parent <= 1) {
            return;
        }
        const auto launcher = exe.arg(parent);
        const auto path = QFile::symLinkTarget(launcher);
        const bool isReal = isSameFile(launcher, path);
        const bool safe = isReal && isProtected(path);
        const auto hash = safe ? QString() : hashOf(launcher);
        if (path.isEmpty() || parentOf(credentials.pid) != parent) {
            return;
        }
        peer.launcherPath = path;
        peer.launcherProtected = safe;
        peer.launcherHash = hash;
    }
#elif defined(Q_OS_WIN)
    struct ProcessHandle
    {
        explicit ProcessHandle(DWORD pid)
            : handle(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid))
        {
        }
        ~ProcessHandle()
        {
            if (handle) {
                CloseHandle(handle);
            }
        }
        Q_DISABLE_COPY(ProcessHandle)

        QString path() const
        {
            wchar_t buffer[4096];
            DWORD size = 4096;
            if (!handle || !QueryFullProcessImageNameW(handle, 0, buffer, &size)) {
                return {};
            }
            return QString::fromWCharArray(buffer, static_cast<int>(size));
        }

        quint64 startTime() const
        {
            FILETIME created, exited, kernel, user;
            if (!handle || !GetProcessTimes(handle, &created, &exited, &kernel, &user)) {
                return 0;
            }
            return (static_cast<quint64>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
        }

        HANDLE handle;
    };

    DWORD parentOf(DWORD pid)
    {
        DWORD parent = 0;
        const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) {
            return 0;
        }
        PROCESSENTRY32W entry;
        entry.dwSize = sizeof(entry);
        for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry)) {
            if (entry.th32ProcessID == pid) {
                parent = entry.th32ParentProcessID;
                break;
            }
        }
        CloseHandle(snapshot);
        return parent;
    }

    bool isSameFile(const QString& a, const QString& b)
    {
        const auto first = QFileInfo(a).canonicalFilePath();
        return !first.isEmpty() && first.compare(QFileInfo(b).canonicalFilePath(), Qt::CaseInsensitive) == 0;
    }

    // Folders where only administrators can write. Asks the system instead of the
    // environment, which whoever started us could have changed.
    bool isProtected(const QString& path)
    {
        const auto file = QDir::fromNativeSeparators(QFileInfo(path).canonicalFilePath());
        wchar_t windows[MAX_PATH];
        const auto size = GetSystemWindowsDirectoryW(windows, MAX_PATH);
        if (file.isEmpty() || size == 0 || size >= MAX_PATH) {
            return false;
        }
        const auto drive = QString::fromWCharArray(windows, 3).replace('\\', '/');
        for (const auto* folder : {"Program Files/", "Program Files (x86)/", "Windows/System32/"}) {
            if (file.startsWith(drive + QString::fromLatin1(folder), Qt::CaseInsensitive)) {
                return true;
            }
        }
        return false;
    }

    // Publisher of the file's Authenticode signature, or empty if it isn't valid
    QString signerOf(const QString& path)
    {
        const auto native = QDir::toNativeSeparators(path).toStdWString();
        WINTRUST_FILE_INFO file = {};
        file.cbStruct = sizeof(file);
        file.pcwszFilePath = native.c_str();
        WINTRUST_DATA data = {};
        data.cbStruct = sizeof(data);
        data.dwUIChoice = WTD_UI_NONE;
        data.fdwRevocationChecks = WTD_REVOKE_NONE;
        data.dwUnionChoice = WTD_CHOICE_FILE;
        data.pFile = &file;
        data.dwStateAction = WTD_STATEACTION_VERIFY;
        data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
        GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
        const auto noWindow = static_cast<HWND>(INVALID_HANDLE_VALUE);

        QString signer;
        if (WinVerifyTrust(noWindow, &action, &data) == ERROR_SUCCESS) {
            auto* provider = WTHelperProvDataFromStateData(data.hWVTStateData);
            auto* chain = provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : nullptr;
            auto* certificate = chain ? WTHelperGetProvCertFromChain(chain, 0) : nullptr;
            if (certificate) {
                wchar_t name[256];
                const auto length =
                    CertGetNameStringW(certificate->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name, 256);
                signer = QString::fromWCharArray(name, static_cast<int>(length) - 1);
            }
        }
        data.dwStateAction = WTD_STATEACTION_CLOSE;
        WinVerifyTrust(noWindow, &action, &data);
        return signer;
    }

    void identify(const QLocalSocket* socket, const QString& expectedProxy, PeerIdentity& peer)
    {
        ULONG pid = 0;
        if (!GetNamedPipeClientProcessId(reinterpret_cast<HANDLE>(socket->socketDescriptor()), &pid) || pid == 0) {
            return;
        }
        const ProcessHandle proxy(pid);
        peer.proxyPath = proxy.path();
        peer.genuineProxy = isSameFile(peer.proxyPath, expectedProxy);

        // Some browsers start the proxy through "cmd.exe /c", so look one step further up
        auto childStart = proxy.startTime();
        auto parentPid = parentOf(pid);
        for (int depth = 0; depth < 2 && parentPid; ++depth) {
            const ProcessHandle parent(parentPid);
            const auto path = parent.path();
            const auto start = parent.startTime();
            // Windows reuses process ids: a parent can't be younger than its child
            if (path.isEmpty() || start == 0 || childStart == 0 || start > childStart) {
                return;
            }
            peer.launcherPath = QDir::fromNativeSeparators(path);
            peer.launcherProtected = isProtected(path);
            const bool isShell =
                peer.launcherProtected && peer.launcherPath.endsWith("/System32/cmd.exe", Qt::CaseInsensitive);
            if (!isShell) {
                break;
            }
            childStart = start;
            parentPid = parentOf(parentPid);
        }
        if (!peer.launcherPath.isEmpty()) {
            peer.launcherSigner = signerOf(peer.launcherPath);
            if (!peer.launcherProtected && peer.launcherSigner.isEmpty()) {
                peer.launcherHash = hashOf(peer.launcherPath);
            }
        }
    }
#endif
} // namespace

PeerIdentity PeerIdentity::of(const QLocalSocket* socket, const QString& expectedProxy)
{
    PeerIdentity peer;
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
    peer.supported = true;
    identify(socket, expectedProxy, peer);
#else
    Q_UNUSED(socket)
    Q_UNUSED(expectedProxy)
#endif
    return peer;
}

bool PeerIdentity::isKnownBrowser() const
{
    if (!genuineProxy || !launcherProtected) {
        return false;
    }
#ifdef Q_OS_WIN
    static const QHash<QString, QString> browsers = {
        {"firefox.exe", "Mozilla Corporation"},
        {"chrome.exe", "Google LLC"},
        {"msedge.exe", "Microsoft Corporation"},
        {"brave.exe", "Brave Software, Inc."},
        {"vivaldi.exe", "Vivaldi Technologies AS"},
        {"opera.exe", "Opera Norway AS"},
    };
    const auto signer = browsers.value(QFileInfo(launcherPath).fileName().toLower());
    return !signer.isEmpty() && signer == launcherSigner;
#else
    static const QStringList browsers = {"firefox",     "firefox-bin", "firefox-esr", "librewolf", "waterfox",
                                         "floorp",      "chrome",      "chromium",    "chromium-browser",
                                         "brave",       "msedge",      "opera",       "vivaldi-bin"};
    return browsers.contains(QFileInfo(launcherPath).fileName());
#endif
}

bool PeerIdentity::isIdentified() const
{
    return !proxyPath.isEmpty() && !launcherPath.isEmpty()
           && (launcherProtected || !launcherSigner.isEmpty() || !launcherHash.isEmpty());
}

bool PeerIdentity::canBeRemembered() const
{
    static const QStringList interpreters = {"python", "pythonw", "perl",  "ruby",       "node", "java",    "javaw",
                                             "php",    "lua",     "sh",    "bash",       "dash", "zsh",     "fish",
                                             "ksh",    "busybox", "env",   "powershell", "pwsh", "cmd",     "wscript",
                                             "cscript", "mshta",  "rundll32", "deno",    "bun",  "systemd", "gdb"};
    // "python3.12" and "Python.exe" are both python
    auto name = QFileInfo(launcherPath).fileName().toLower();
    if (name.endsWith(".exe")) {
        name.chop(4);
    }
    while (!name.isEmpty() && (name.back().isDigit() || name.back() == '.' || name.back() == '-')) {
        name.chop(1);
    }
    return isIdentified() && !interpreters.contains(name);
}

QString PeerIdentity::trustKey() const
{
    // Updates replace the program, so prefer what stays the same across them
    QString anchor;
    if (launcherProtected) {
        anchor = QStringLiteral("protected");
    } else if (!launcherSigner.isEmpty()) {
        anchor = QStringLiteral("signer=") + launcherSigner;
    } else {
        anchor = QStringLiteral("sha256=") + launcherHash;
    }
    return QStringList({genuineProxy ? QStringLiteral("proxy") : proxyPath, launcherPath, anchor}).join('|');
}
