# Code signing policy

**The releases aren't signed with a certificate yet.** KeePassXL is going to ask for one to the [SignPath Foundation](https://signpath.org), which gives them for free to open source projects. If it is granted: free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

* **Author, reviewer and approver:** [Federico Duprat (DevGn0m3)](https://github.com/DevGn0m3)
* Contributions by others are reviewed before they are merged.
* Only files built by [GitHub Actions](.github/workflows/xl-release.yml) from this repository are signed, and each release is approved by hand.
* [Privacy policy](PRIVACY.md)

Meanwhile, and also afterwards, you can check that a file was built here from the public source:

```
gh attestation verify <file> --repo DevGn0m3/KeePassXL
```
