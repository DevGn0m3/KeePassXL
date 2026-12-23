<div align="center">

  <h1>
    <img src="logo.png" width="60" height="60" alt="Logo"/> 
    <br>
    KeePassXL
  </h1>

  <!-- Badges en fila horizontal -->
  ![Static Badge](https://img.shields.io/badge/License-GPL--2.0%20%2F%20GPL--3.0-blue)
  ![Static Badge](https://img.shields.io/badge/Platform-Windows%20%7C%20Linux%20%7C%20macOS-green)
  ![Static Badge](https://img.shields.io/badge/Status-Active_Fork-orange)
  ![Static Badge](https://img.shields.io/github/issues/DevGn0m3/KeePassXL/Help%20Wanted)
  ![Help Wanted](https://img.shields.io/badge/help%20wanted-contribute-blue)


</div>



**KeePassXL** (Cross-Platform Language / Mnemonic) is a modern, secure, and open-source password manager evolved from the original KeePassXC core. While preserving 100% compatibility with the offline KDBX encrypted format, KeePassXL bridges the critical gap between rigorous mathematical cryptography and real-world human memory. 

Traditional single-language Diceware methods generate chaotic, disconnected strings of text that humans struggle to visualize. This psychological friction often drives users to lower their word count or write master keys down. **KeePassXL introduces an Advanced Multi-Language Grammatical Passphrase Generator**, allowing advanced power-users to build custom linguistic templates that weave dynamic vocabulary from separate uncorrelated databases (e.g., English, Spanish, German, Quechua, Nahuatl) alongside custom connector strings, *CamelCase* enforcement, and localized trailing safety patterns. 

By creating an unpredictable "Blind Entropy" sentence structure, KeePassXL effectively breaks modern threat models—including massive neural-network password crackers (such as PassGAN) and AI-driven token probability optimizations—while keeping your master key profoundly memorable.

---

## ⚡ The Evolution: Intelligent Passphrases

In the password generator's **Template** tab (or `keepassxc-cli template`), you write the structure and KeePassXL fills it with random choices from the operating system's generator:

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

### Keys in memory
* The master password hash, key file and database key are stored XORed with a random mask that changes on every use. Both parts are kept in separate locked allocations.
* Temporary copies of those keys are wiped as soon as they are used. On Linux, everything the process frees is wiped too. On Windows, so is everything that Qt frees.
* A test scans the process's own memory and fails if it finds the master password or those keys, with the database open or closed.
* **Limits:** entries are still in clear while the database is unlocked. An attacker who can read the whole memory and knows KeePassXL can rebuild a masked key.

### Who can connect as a browser
A program that copies the extension's keys from your browser profile could ask KeePassXC for passwords. KeePassXL also checks which program opened the connection:

* Known browsers installed where only an administrator can write connect without questions. On Windows, their digital signature is checked too.
* Anything else waits until you choose **Block**, **Allow this time** or **Always allow**. If an allowed program is replaced by another one, you are asked again.
* To turn it off or forget allowed programs: **Settings → Browser Integration → Advanced**.
* **Limits:** it can't detect code injected into the browser itself. On macOS it isn't available yet.

### Windows
Each version of `master` is built and tested on Windows. Download the ZIP from the latest run of [the Windows workflow](https://github.com/DevGn0m3/KeePassXL/actions/workflows/xl-windows.yml); it works without installing. It isn't digitally signed, so Windows may show a warning.

---

## Features List

KeePassXL inherits all the rock-solid, production-grade features of the KeePassXC codebase while focusing our independent pipeline on generator upgrades.

### Core Features
* **Format Stability:** Create, open, and save standard databases in the KDBX format (Fully compatible with KeePass, KeePassXC, Strongbox, and KeePassDX).
* **Advanced Password & Passphrase Generator** with multi-dictionary and hybrid semantic syntax support.
* **Masked Keys in Memory:** The database key is never stored in clear while the database is open. See [Keys in memory](#keys-in-memory).
* **Local First:** Operates entirely offline—giving you total control over where to store your encrypted vault, from local drives to secure self-hosted clouds.
* **Browser Integration:** Native handshake with Google Chrome, Mozilla Firefox, Microsoft Edge, Chromium, Vivaldi, Brave, and Tor-Browser (including Passkeys support).
* **Hardware Token Security:** Integrated YubiKey and OnlyKey challenge-response authentication mechanisms.
* **Data Migration:** Easy import pipelines from CSV, 1Password, Bitwarden, Proton Pass, and legacy formats.

### Advanced Capabilities
* **System Integrations:** SSH Agent integration and FreeDesktop.org Secret Service capabilities (to seamlessly replace Gnome Keyring, etc.).
* **Command Line Utility:** Full access to your vault via `keepassxc-cli`.
* **Deep Diagnostic Reports:** Database password health tracking, HIBP (Have I Been Pwned) integration, and password auditing statistics.
* **Cipher Choices:** AES-256, Twofish, and ChaCha20 encryption standards.

---

## 🛠️ Building & Contributing

KeePassXL is natively built on a powerful, cross-platform **C++ (Qt)** architecture. Modifying code in Windows compiles identically for Linux or macOS. 

### Development Roadmap & Community Help
Our core cryptographic upgrade is currently actively developed on Windows environments. We are a community-first fork that rejects rigid developmental constraints. 
* **If you are a C++ / Qt developer (especially on Linux or macOS):** We are actively looking for contributors to help optimize our dynamic string parser pull-requests and maintain deployment packages (.deb, Flatpak, .dmg).
* To learn how to build the application from source code, please review the [Build and Install](./INSTALL.md) guide.

Please check our [Issue Tracker](https://github.com) and filter by the **"Help Wanted"** label to see how you can help advance real-world password security.

---

### Updating from KeePassXC
KeePassXL shares git history with KeePassXC, so updates are ordinary merges:

* Every Monday a GitHub Action merges the latest stable KeePassXC, builds it, runs the tests and opens a pull request. Merge it with **Create a merge commit**, never squash or rebase.
* To do it by hand: `utils/xl-sync.sh`.

KeePassXL's own code lives in `src/xl/` and `tests/xl/`, which don't exist upstream. The few lines that connect it to upstream files are marked `KPXL-HOOK`, and both the script and the tests fail if an update drops one.

---

## Generative AI & Code Integrity

We acknowledge that Generative AI is a standard element of modern development environments. Contributions leveraging AI assistants or automated agents are welcome, provided they go through our thorough review process. **Any automated or vibe-coded PR submissions must be transparently documented in the pull request.** Security and rigorous code inspection remain absolute.

---

## License

KeePassXL is proudly community-driven open-source software licensed under the **GPL-2 or GPL-3**. In accordance with the General Public License copyleft terms, this codebase remains fully open, free, and accessible to the public forever. Additional licensing details for third-party files can be found in the [COPYING](./COPYING) file.
