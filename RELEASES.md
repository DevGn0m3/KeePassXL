# Releases

The first section whose title is the version in `utils/xl-version` becomes the text of the release.

## 1.0.0-beta7

Based on KeePassXC 2.8.0. **It is a beta: keep a backup of your database.** This version is about quality.

**New**
- **Emergency kit**, in Reports → Protection: a page to print and complete by hand, so that you or someone you trust can open the database.

**Fixed**
- KeePassXL could close by itself when starting with a database open. The mistake comes from KeePassXC.
- Some texts said KeePassXL where they meant KeePassXC, as in the option to use the official extension, and others weren't translated.
- Extension 1.3.0: the toolbar and the fields still had KeePassXC's icon, and it announced new versions of KeePassXC and sent people to download them.

- The extension could save a new password with the username of another site, and it never forgot the last login sent in a tab. Both come from KeePassXC-Browser.
- The browser settings sent people to download the official extension instead of KeePassXL-Browser.
- On Windows, the Ocean design almost had no spaces between words, and the chosen category of the settings was hard to read.

**Tests**
- Each release now uses the extension in a real Chrome: it connects, fills in, saves, adds an address to a login and stops when the database is locked.
- Every week, garbage is given to the code that reads data from outside, looking for crashes.
- Every window is opened on Windows and Linux.

**Which file**
- `windows-x64-setup.exe`: installer for Windows 10 and 11
- `windows-x64-portable.zip`: Windows, without installing
- `linux-x86_64.AppImage`: Linux with glibc 2.39 or later (Kali, Ubuntu 24.04, Fedora 40)
- `KeePassXL-Browser`: the extension, for Chromium and for Firefox. Update it together with the app.

**Known limits**
- The files have no commercial signature, so Windows may show a warning.
- In Firefox, if there is no `xpi` file here, the extension can only be loaded temporarily.
- There is no macOS version.

## 1.0.0-beta6

Based on KeePassXC 2.8.0. **It is a beta: keep a backup of your database.**

**New**
- **Reports → Protection** shows how the database would resist an ordinary computer, a quantum one and an AI that guesses passwords.
- **Strengthen** changes an existing database to Argon2id with 64 MiB, 256 MiB or 1 GiB. It makes a copy first, and opens the result to check it. The file is still standard KDBX 4.
- It checks the master password: names, dates, changed letters and words in the languages of all the word lists, not only English.
- When a new master password looks invented by a person, it offers a random passphrase.
- New databases use Argon2id with 256 MiB, or less if the computer is slow. `keepassxl-cli db-create` used AES-KDF, which is much weaker, and now uses it too.

**Before strengthening:** AutoFill on iPhone and iPad may not be able to open databases that need more than 64 MiB. Choose that option if you use them.

The extension is the same as in beta4.

**Which file**
- `windows-x64-setup.exe`: installer for Windows 10 and 11
- `windows-x64-portable.zip`: Windows, without installing
- `linux-x86_64.AppImage`: Linux with glibc 2.39 or later (Kali, Ubuntu 24.04, Fedora 40)
- `KeePassXL-Browser`: the extension, for Chromium and for Firefox. Update it together with the app.

**Known limits**
- The files have no commercial signature, so Windows may show a warning.
- In Firefox, if there is no `xpi` file here, the extension can only be loaded temporarily.
- There is no macOS version.

## 1.0.0-beta5

Based on KeePassXC 2.8.0. **It is a beta: keep a backup of your database.**

**New**
- **Help → About** explains the post-quantum cryptography, and says whether that build has it. It also has the right name, website and maintainers.
- The README has a section about [post-quantum cryptography](https://github.com/DevGn0m3/KeePassXL#-post-quantum-cryptography): what is protected, how, and what isn't.
- [README en español](https://github.com/DevGn0m3/KeePassXL/blob/master/README.es.md).

The extension is the same as in beta4.

**Which file**
- `windows-x64-setup.exe`: installer for Windows 10 and 11
- `windows-x64-portable.zip`: Windows, without installing
- `linux-x86_64.AppImage`: Linux with glibc 2.39 or later (Kali, Ubuntu 24.04, Fedora 40)
- `KeePassXL-Browser`: the extension, for Chromium and for Firefox. Update it together with the app.

**Known limits**
- The files have no commercial signature, so Windows may show a warning.
- In Firefox, if there is no `xpi` file here, the extension can only be loaded temporarily.
- There is no macOS version.

## 1.0.0-beta4

Based on KeePassXC 2.8.0. **It is a beta: keep a backup of your database.** This version is about security.

**New**
- **TOTP keys and attachments are masked in memory** too, like passwords.
- The result of a review of KeePassXL's own code:
  - The question that the extension asks about stored logins is limited, so that it can't be used to try passwords.
  - An address without HTTPS can't be added to an entry that uses it.
  - The old accounts report doesn't follow a site that redirects to your own network.
  - "Forget allowed programs" also takes back the permissions given only until KeePassXL is closed.
  - The tools that build the AppImage are fixed versions, and their contents are checked.
- **KeePassXL-Browser 1.2.0** has its own icon in Firefox, which has to be version 140 or later.
- [Security](https://github.com/DevGn0m3/KeePassXL/blob/master/SECURITY.md), [privacy](https://github.com/DevGn0m3/KeePassXL/blob/master/PRIVACY.md) and [code signing](https://github.com/DevGn0m3/KeePassXL/blob/master/CODE_SIGNING.md) policies.

**Which file**
- `windows-x64-setup.exe`: installer for Windows 10 and 11
- `windows-x64-portable.zip`: Windows, without installing
- `linux-x86_64.AppImage`: Linux with glibc 2.39 or later (Kali, Ubuntu 24.04, Fedora 40)
- `KeePassXL-Browser`: the extension, for Chromium and for Firefox. Update it together with the app.

**Known limits**
- The files have no commercial signature, so Windows may show a warning.
- In Firefox, if there is no `xpi` file here, the extension can only be loaded temporarily.
- There is no macOS version.

## 1.0.0-beta3

Based on KeePassXC 2.8.0. **It is a beta: keep a backup of your database.**

**New**
- **Old accounts report** (Reports → Old accounts). It finds out which sites don't exist anymore, which are for sale or changed owner after you saved the login, and which need a look. Then it helps you go through them one by one. It never sends a username or a password, and does nothing until you start it.
- **Six designs** (View → Appearance): Graphite, Ocean, Paper, Terminal, Aurora and High contrast, each one dark and light, with their own colors, shapes and typeface. The whole program changes while you choose.
- **Typefaces:** any one installed, or a font file of yours, also for passwords. It finds Aptos if Office downloaded it. Inter, Manrope, IBM Plex Serif, JetBrains Mono and Atkinson Hyperlegible are included.
- **Your own icons:** use any style of Font Awesome Pro, or another collection of SVG files, from a folder of your computer.

**Which file**
- `windows-x64-setup.exe`: installer for Windows 10 and 11
- `windows-x64-portable.zip`: Windows, without installing
- `linux-x86_64.AppImage`: Linux with glibc 2.39 or later (Kali, Ubuntu 24.04, Fedora 40)
- `KeePassXL-Browser`: the extension, for Chromium and for Firefox. The same as in beta2.

**Known limits**
- The files have no commercial signature, so Windows may show a warning.
- In Firefox the extension can only be loaded temporarily until Mozilla signs it.
- There is no macOS version.

## 1.0.0-beta2

Based on KeePassXC 2.8.0. **It is a beta: keep a backup of your database.**

**New**
- **Duplicates report** (Reports → Duplicates). It finds the entries that importing from several browsers leaves repeated, and tells apart exact copies, the same login with other data, and the same user with another password. Exact copies are merged with one click. Nothing is lost: what only the others have is added to the one that is kept, the rest go to the recycle bin, and a copy of the file is made first. It is also offered after an import.
- **KeePassXL-Browser 1.1.0** no longer offers to save what is already stored. It checks all your entries, ignores the case of the username, and understands logins in two steps. If the login is stored for another address of the same site, it offers to add this one.
- KeePassXL's own texts are now in Spanish too.

**Which file**
- `windows-x64-setup.exe`: installer for Windows 10 and 11
- `windows-x64-portable.zip`: Windows, without installing
- `linux-x86_64.AppImage`: Linux with glibc 2.39 or later (Kali, Ubuntu 24.04, Fedora 40)
- `KeePassXL-Browser`: the extension, for Chromium and for Firefox. Update it together with the app.

**Known limits**
- The files have no commercial signature, so Windows may show a warning.
- In Firefox the extension can only be loaded temporarily until Mozilla signs it.
- There is no macOS version.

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
