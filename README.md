<div align="center">

  <h1>
    <img src="logo.png" width="60" height="60" alt="Logo"/> 
    <br>
    KeePassXL
  </h1>

  <!-- Badges en fila horizontal -->
  ![Static Badge](https://img.shields.io/badge/License-GPL--2.0%20%2F%20GPL--3.0-blue)
  ![Static Badge](https://img.shields.io/badge/Platform-Windows%20%7C%20Linux-green)
  ![Static Badge](https://img.shields.io/badge/Status-Active_Fork-orange)
  ![Static Badge](https://img.shields.io/github/issues/DevGn0m3/KeePassXL/Help%20Wanted)
  ![Help Wanted](https://img.shields.io/badge/help%20wanted-contribute-blue)
  ![Post-quantum](https://img.shields.io/badge/Post--quantum-ML--KEM--1024-purple)

  **English** · [Español](README.es.md)

</div>



**KeePassXL** (Cross-Platform Language / Mnemonic) is a modern, secure, and open-source password manager evolved from the original KeePassXC core. While preserving 100% compatibility with the offline KDBX encrypted format, KeePassXL bridges the critical gap between rigorous mathematical cryptography and real-world human memory. 

Traditional single-language Diceware methods generate chaotic, disconnected strings of text that humans struggle to visualize. This psychological friction often drives users to lower their word count or write master keys down. **KeePassXL introduces an Advanced Multi-Language Grammatical Passphrase Generator**, allowing advanced power-users to build custom linguistic templates that weave dynamic vocabulary from separate uncorrelated databases (e.g., English, Spanish, German, Quechua, Nahuatl) alongside custom connector strings, *CamelCase* enforcement, and localized trailing safety patterns. 

By creating an unpredictable "Blind Entropy" sentence structure, KeePassXL effectively breaks modern threat models—including massive neural-network password crackers (such as PassGAN) and AI-driven token probability optimizations—while keeping your master key profoundly memorable.

---

## 🔐 Post-quantum cryptography

A large enough quantum computer would break the public-key cryptography used today, such as X25519 and RSA. Whoever records the traffic now could read it then. This is what KeePassXL does about it, part by part:

| Part | Protection | Against a quantum computer |
|---|---|---|
| Channel between KeePassXL and KeePassXL-Browser | X25519 **and** ML-KEM-1024 ([FIPS 203](https://csrc.nist.gov/pubs/fips/203/final)), combined with HKDF-SHA-256 | Both would have to be broken. Without the post-quantum part, the extension refuses to connect |
| Database file (`.kdbx`) | AES-256, Twofish or ChaCha20, with 256-bit keys | It uses no public-key cryptography. The best known attack, Grover's, leaves 128 bits |
| Master password | Argon2id with 256 MiB in new databases, and a [report to strengthen the old ones](#protection-of-the-database) | It depends on how strong it is. The [template generator](#-the-evolution-intelligent-passphrases) shows the bits left after an ideal quantum attack |

**What it doesn't cover:**
* The official KeePassXC-Browser extension, which keeps its usual encryption (X25519).
* Passkeys, SSH keys and the connections to websites: each site or server chooses their algorithms.
* Someone who can already read the memory of your computer. That has nothing to do with quantum computers: see [Keys in memory](#keys-in-memory).

ML-KEM comes from the [Botan](https://botan.randombit.net) library in the program, and from [noble-post-quantum](https://github.com/paulmillr/noble-post-quantum) in the extension. The way they are combined is KeePassXL's own, and hasn't had an independent audit yet. **Help → About** says whether your build includes it: Botan 3.6 or later is needed, and the files in Releases have it.

---

## ⚡ The Evolution: Intelligent Passphrases

In the password generator's **Template** tab (or `keepassxl-cli template`), you write the structure and KeePassXL fills it with random choices from the operating system's generator:

`[Word:ES:title] [Word:EN] [Word:ES]-[Pattern:dds]`

| Element | Produces |
|---|---|
| `[Word:ES]` | A random word from a list: `ES`, `EN`, `DE`, `FR`, `IT`, `PT-BR`, `CA`, `EN-ADJECTIVES`, `EN-NOUNS`, or any list you add |
| `[Word:ES:title]` | The same with its case changed: `title`, `upper` or `lower` |
| `[Pattern:dluas]` | One character per letter: digit, lowercase, uppercase, alphanumeric, symbol |
| `[Any:-_.]` | One of those characters |

* **Indigenous languages of the Americas:** `quechua`, `guarani`, `aymara`, `nahuatl`, `kiche`, `bororo`, `tupinamba`.
* **Ancient languages:** `latin`, `ancient-greek`, `gothic`, `old-norse`, `old-english`, `akkadian`.
* **Any other language:** **Import dictionary…** turns a Hunspell dictionary, a table or a plain text, such as a digitized book, into a wordlist. It can reduce words to a-z so that you can type them on any keyboard.
* **Honest entropy audit:** only random choices count. The template itself is assumed to be known to the attacker, and words that could run together are discounted.
* **Quantum reference:** the audit also shows the ideal Grover attack, which halves the bits.

### Protection of the database
AI doesn't break encryption, but it is good at guessing passwords, because it learns how people make them. **Reports → Protection** shows how the file would resist someone who has a copy of it, and what to improve:

* **Cost of each attempt:** **Strengthen** changes the database to Argon2id with more memory, which is what slows down graphics cards. It makes a copy of the file first, and opens the new one to check it. It is still standard KDBX 4, for KeePass, KeePassXC and the apps for phones, as long as they have that memory: 64 MiB, 256 MiB or 1 GiB, as you choose.
* **Master password:** write it, and KeePassXL looks for names, dates, words of any of its lists, changed letters ("C0ntr4s3ña") and keyboard rows. It isn't kept, and it doesn't leave your computer.
* **Second factor:** whether there is a key file or a hardware key.
* When you choose a master password that looks invented, it offers a random passphrase instead.
* **Emergency kit:** a page to print with the steps to open the database, for someone you trust or for yourself. The password isn't in the file: there are lines to write it by hand.
* **Limits:** a sentence of common words that you made up gets more bits than it deserves. The copies made before strengthening keep the previous protection, so delete them when everything works.

### Keys in memory
* The master password hash, key file and database key are stored XORed with a random mask that changes on every use. Both parts are kept in separate locked allocations.
* Temporary copies of those keys are wiped as soon as they are used. On Linux, everything the process frees is wiped too. On Windows, so is everything that Qt frees.
* A test scans the process's own memory and fails if it finds the master password or those keys, with the database open or closed.
* Passwords, additional attributes, TOTP keys and attachments of the entries are masked too, and only exist in clear while they are being used.
* **Limits:** titles, user names, URLs and notes are in clear while the database is unlocked. An attacker who can read the whole memory and knows KeePassXL can rebuild a masked key.

### Who can connect as a browser
A program that copies the extension's keys from your browser profile could ask KeePassXC for passwords. KeePassXL also checks which program opened the connection:

* Known browsers installed where only an administrator can write connect without questions. On Windows, their digital signature is checked too.
* Anything else waits until you choose **Block**, **Allow this time** or **Always allow**. If an allowed program is replaced by another one, you are asked again.
* To turn it off or forget allowed programs: **Settings → Browser Integration → Advanced**.
* **Limits:** it can't detect code injected into the browser itself. On macOS it isn't available yet.

### Duplicates
**Reports → Duplicates** finds repeated logins, such as those left by importing from Firefox, Chrome and Android:

* **Identical:** same site, user and password, and nothing contradicts. They can be merged all at once.
* **Same login, with differences:** other subdomain, app, notes, title... It shows what merging would do.
* **Conflicts:** same site and user, but another password, TOTP or passkey. You choose which one to keep.

Merging adds to one entry what only the others have, and moves the others to the recycle bin. A copy of the database is made before the first merge. Folders shared with KeeShare are left out.

KeePassXL-Browser uses the same rules, so it only offers to save logins that aren't stored yet.

### Old accounts
**Reports → Old accounts** checks the sites of your logins, a few at a time, and sorts them:

* **They don't exist anymore:** no address, or a domain that nobody owns.
* **Suspicious:** the domain is for sale, or was registered after you saved the login. Don't type your password there.
* **To review:** they go to another company, have an invalid certificate, don't answer...

It connects to the home page of each site without cookies, and asks the date of the domain to its registry (RDAP). Usernames, passwords and full addresses are never sent, but your network and those services can see which sites are asked for. It doesn't log in by itself: it would give old passwords to whoever owns the domain now, and sites don't tell a closed account from a wrong password.

### Appearance
**View → Appearance** has six designs, dark and light, and lets you choose the typefaces and icons. Fonts and icons that you add stay in your settings folder. Collections like Font Awesome Pro can be used, but not redistributed, so they aren't part of KeePassXL.

### Browser extension
KeePassXL-Browser is KeePassXL's own extension, with the [post-quantum channel](#-post-quantum-cryptography). The official KeePassXC-Browser also works, with its usual encryption.

* **Chrome, Edge, Brave and Vivaldi:** download the *chromium* ZIP from [Releases](https://github.com/DevGn0m3/KeePassXL/releases), unzip it, open `chrome://extensions`, turn on **Developer mode** and choose **Load unpacked**.
* **Firefox:** open the *firefox.xpi* file from Releases. If there isn't one, Mozilla hasn't signed that version, and the ZIP can only be loaded temporarily, from `about:debugging`.
* Its source and how to build it are in [browser-extension](browser-extension).

### Next to KeePassXC
Both can be installed. KeePassXL has its own settings, and copies KeePassXC's the first time it runs. The official extension can only talk to one of them: it stays with KeePassXC if it was there first, unless you change it in **Settings → Browser Integration → Advanced**.

### Download
From [Releases](https://github.com/DevGn0m3/KeePassXL/releases): a Windows installer, a portable ZIP and a Linux AppImage. They aren't signed with a [certificate](CODE_SIGNING.md) yet, so Windows may show a warning. To check that a file was built here from the public source:

`gh attestation verify <file> --repo DevGn0m3/KeePassXL`

---

## Features List

KeePassXL inherits all the rock-solid, production-grade features of the KeePassXC codebase while focusing our independent pipeline on generator upgrades.

### Core Features
* **Format Stability:** Create, open, and save standard databases in the KDBX format (Fully compatible with KeePass, KeePassXC, Strongbox, and KeePassDX).
* **Advanced Password & Passphrase Generator** with multi-dictionary and hybrid semantic syntax support.
* **Masked Keys in Memory:** The database key is never stored in clear while the database is open. See [Keys in memory](#keys-in-memory).
* **Post-Quantum Browser Channel:** X25519 and ML-KEM-1024 together. See [Post-quantum cryptography](#-post-quantum-cryptography).
* **Local First:** Operates entirely offline—giving you total control over where to store your encrypted vault, from local drives to secure self-hosted clouds.
* **Browser Integration:** Native handshake with Google Chrome, Mozilla Firefox, Microsoft Edge, Chromium, Vivaldi, Brave, and Tor-Browser (including Passkeys support).
* **Hardware Token Security:** Integrated YubiKey and OnlyKey challenge-response authentication mechanisms.
* **Data Migration:** Easy import pipelines from CSV, 1Password, Bitwarden, Proton Pass, and legacy formats.

### Advanced Capabilities
* **System Integrations:** SSH Agent integration and FreeDesktop.org Secret Service capabilities (to seamlessly replace Gnome Keyring, etc.).
* **Command Line Utility:** Full access to your vault via `keepassxl-cli`.
* **Deep Diagnostic Reports:** Database password health tracking, HIBP (Have I Been Pwned) integration, and password auditing statistics.
* **Cipher Choices:** AES-256, Twofish, and ChaCha20 encryption standards.

---

## 🛠️ Building & Contributing

KeePassXL is natively built on a powerful, cross-platform **C++ (Qt)** architecture. Modifying code in Windows compiles identically for Linux or macOS. 

### Development Roadmap & Community Help
Our core cryptographic upgrade is currently actively developed on Windows environments. We are a community-first fork that rejects rigid developmental constraints. 
* **If you are a C++ / Qt developer (especially on Linux or macOS):** We are actively looking for contributors to help optimize our dynamic string parser pull-requests and maintain deployment packages (.deb, Flatpak, .dmg).
* To learn how to build the application from source code, please review the [Build and Install](./INSTALL.md) guide.

Please check our [Issue Tracker](https://github.com/DevGn0m3/KeePassXL/issues) and filter by the **"Help Wanted"** label to see how you can help advance real-world password security.

---

### Updating from KeePassXC
KeePassXL shares git history with KeePassXC, so updates are ordinary merges:

* Every Monday a GitHub Action merges the latest stable KeePassXC, builds it, runs the tests and opens a pull request that lists what is new, sorted into security, fixes and features. Nothing reaches `master` until someone decides.
* To adopt everything, merge it with **Create a merge commit**, never squash or rebase. To adopt only some changes, use `git cherry-pick -x`.
* `utils/xl-sync.sh --report` shows the same list at any time.
* To do it by hand: `utils/xl-sync.sh`.

KeePassXL's own code lives in `src/xl/` and `tests/xl/`, which don't exist upstream. The few lines that connect it to upstream files are marked `KPXL-HOOK`, and both the script and the tests fail if an update drops one.

---

## Generative AI & Code Integrity

We acknowledge that Generative AI is a standard element of modern development environments. Contributions leveraging AI assistants or automated agents are welcome, provided they go through our thorough review process. **Any automated or vibe-coded PR submissions must be transparently documented in the pull request.** Security and rigorous code inspection remain absolute.

---

## Security, privacy and code signing

* [Security](SECURITY.md): how to report a vulnerability in private, and what this program can and can't protect.
* [Privacy policy](PRIVACY.md): what it connects to, and when.
* [Code signing policy](CODE_SIGNING.md): who approves the releases, and how to check them.

---

## License

KeePassXL is proudly community-driven open-source software licensed under the **GPL-2 or GPL-3**. In accordance with the General Public License copyleft terms, this codebase remains fully open, free, and accessible to the public forever. Additional licensing details for third-party files can be found in the [COPYING](./COPYING) file.
