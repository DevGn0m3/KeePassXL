# Releases

The first section whose title is the version in `utils/xl-version` becomes the text of the release.

## 1.0.0-beta1

First version of KeePassXL, based on KeePassXC 2.8.0. **It is a beta: keep a backup of your database.** It uses the same KDBX format, so you can go back to KeePassXC at any time.

**New**
- Its own name, icon, theme and settings. It can be installed next to KeePassXC and copies its settings the first time.
- Passphrase generator with templates, 22 wordlists, including indigenous languages of the Americas and ancient languages, and an entropy audit. It can import any dictionary or text.
- Keys and entry passwords are masked in memory, and temporary copies are wiped.
- Asks before an unknown program connects as a browser.
- KeePassXL-Browser, an extension with a hybrid post-quantum channel (X25519 + ML-KEM-1024).
- Six security fixes that are not in KeePassXC 2.8.0.

**Which file**
- `windows-x64-setup.exe`: installer for Windows 10 and 11
- `windows-x64-portable.zip`: Windows, without installing
- `linux-x86_64.AppImage`: Linux with glibc 2.39 or later (Kali, Ubuntu 24.04, Fedora 40)
- `KeePassXL-Browser`: the extension, for Chromium and for Firefox

**Known limits**
- The files have no commercial signature, so Windows may show a warning.
- In Firefox the extension can only be loaded temporarily until Mozilla signs it.
- There is no macOS version.
