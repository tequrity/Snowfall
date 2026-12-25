# Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by
[SignPath Foundation](https://signpath.org/).

## What is signed

Only the Windows packages of Snowfall built from this repository by GitHub Actions
([`.github/workflows/windows.yml`](.github/workflows/windows.yml), run by
[`release.yml`](.github/workflows/release.yml) for a release tag):

- `Snowfall-<version>-windows-setup.exe` (installer)
- `Snowfall-<version>-windows-portable.zip` (the program files inside it)

Nothing built on a personal machine is signed, and no third-party program is signed under this certificate. The
Qt libraries and the Microsoft Visual C++ runtime shipped next to `snowfall.exe` are upstream files and keep their
own signatures (or none).

Every signing request is approved by hand.

## Team and roles

| Role | Members |
|---|---|
| Authors (commit without further review) | [tequrity](https://github.com/tequrity) |
| Reviewers (review changes from anyone else) | [tequrity](https://github.com/tequrity) |
| Approvers (approve each signing request) | [tequrity](https://github.com/tequrity) |

All members use multi-factor authentication on GitHub and on SignPath.

## Privacy policy

Snowfall does not collect, store or send any personal data. It contacts only GitHub — `api.github.com` to check for a
new version, `github.com` (and GitHub's download servers it redirects to) to download it — and only while the setting *Check for new versions once a day* is on
(settings window → *Updates*; it can be turned off there), or when the person clicks *Check for updates*. Those
requests carry nothing but what any web request carries (the IP address and a user agent `Snowfall/<version>`);
GitHub's own [privacy statement](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement)
applies to them. Nothing else is sent anywhere.
