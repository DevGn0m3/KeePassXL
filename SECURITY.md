# Security

## Reporting a vulnerability

Use [Report a vulnerability](https://github.com/DevGn0m3/KeePassXL/security/advisories/new), which is private. Please don't open an issue. Say which version it is, how to reproduce it and what someone could get from it. You'll get an answer within a week.

If it also happens in KeePassXC, report it [to them](https://github.com/keepassxreboot/keepassxc/security) too: most of the code is theirs.

Only the latest release gets fixes.

## What KeePassXL adds, and what it can't do

* **Memory:** keys, passwords, additional attributes, TOTP keys and attachments are masked while a database is unlocked, and only exist in clear while they are used. This stops memory scanners, swapped pages and partial dumps. It doesn't stop a program with administrator rights, or one that can control KeePassXL's process and knows how to put the parts together. Titles, usernames, URLs, notes and whatever is on the screen are in clear.
* **Browser channel:** the hybrid key exchange (X25519 and ML-KEM-1024) protects what is recorded today from a quantum computer in the future. Like KeePassXC's, it doesn't by itself prove who is at the other end: that is what the association and the check of connected programs are for.
* **Connected programs:** the check identifies which program starts the connection. It can't notice one that has taken control of a browser.
* **Old accounts report:** it connects to the sites of your logins. It never sends usernames, passwords or full addresses.
* None of this code has been audited by a third party.
