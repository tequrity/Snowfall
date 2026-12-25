# Code signing (Windows) — SignPath Foundation

Why: unsigned Windows installers trigger SmartScreen ("Windows protected your PC"). A commercial certificate costs
money; [SignPath Foundation](https://signpath.org/) signs open-source projects for free, with a certificate issued
to the Foundation (the signed files show *SignPath Foundation* as publisher). The private key stays in SignPath's
HSM; SignPath signs only what GitHub Actions built from this public repository.

Facts below were checked on 2026-12-25 against [signpath.org/terms](https://signpath.org/terms) and
[docs.signpath.io → GitHub](https://docs.signpath.io/trusted-build-systems/github). Re-read the terms before
applying: they change.

## Requirements and where Snowfall stands

| Requirement (SignPath Foundation terms) | Snowfall |
|---|---|
| OSI-approved license, no commercial dual licensing, no proprietary components (system libraries allowed) | ✓ MIT; Qt (LGPL) and the MSVC runtime ship as upstream files |
| No malware / PUP, no hacking tools | ✓ |
| Actively maintained, already released in the form to be signed | ✓ releases on GitHub since 1.4.0 (unsigned) |
| Functionality described on the download page | ✓ README and release notes |
| Built from source in a verifiable way; build scripts and CI config are reviewed as source | ✓ `.github/workflows/windows.yml` + `packaging/windows/*.ps1`, tools pinned by sha256 |
| MFA for every team member on GitHub **and** SignPath | ☐ maintainer: turn on 2FA on GitHub (check) and on the SignPath account |
| Code signing policy on the project home page, the words "Code signing policy" on the home and download pages | ☐ `CODE_SIGNING.md` exists; link it from README and the release notes (see below) |
| Attribution: "Free code signing provided by SignPath.io, certificate by SignPath Foundation" (with links) | ✓ in `CODE_SIGNING.md` |
| Team roles listed (authors, reviewers, approvers) | ✓ tequrity in all three roles |
| Privacy policy, or a statement that nothing is sent unless the user asks | ✓ in `CODE_SIGNING.md` (update check only, can be turned off) |
| Software sending data to systems the user did not choose: describe it in a privacy policy, **show it during installation**, offer a way to turn it off | ☐ the setting exists; the installer does not mention it yet — add a line to the installer (e.g. an info page or the *Check for updates* task) before applying |
| Has an uninstaller; no system changes without warning | ✓ Inno Setup uninstaller; per-user install, no admin rights |
| Sign only own artifacts; product name = project name, the same version in every file (enforced by SignPath metadata restrictions) | ✓ `snowfall.rc.in` sets ProductName *Snowfall* and the version from `VERSION` |
| Every signing request approved manually | ✓ planned: signing policy `release-signing` with manual approval |

## Steps for the maintainer

1. **2FA**: GitHub → Settings → Password and authentication → enable two-factor authentication (if not on yet).
2. **Policy page links**: add a line to `README.md` and to `packaging/release-notes-head.md`, e.g.
   `Code signing policy: [CODE_SIGNING.md](CODE_SIGNING.md)` (the terms want the words "Code signing policy" on
   the home page and the download page).
3. **Installer privacy note**: mention the daily update check (and that it can be turned off in the settings) in the
   installer; then release once more (the terms want the signed form already released).
4. **Apply**: <https://signpath.org/apply> — project Snowfall, repository `https://github.com/tequrity/Snowfall`,
   license MIT, build system GitHub Actions, policy page
   `https://github.com/tequrity/Snowfall/blob/main/CODE_SIGNING.md`. Wait for the approval e-mail.
5. **Set up SignPath** (after approval; [docs](https://docs.signpath.io/trusted-build-systems/github)):
   - turn on MFA on the SignPath account;
   - Organization → Trusted build systems → add the predefined **GitHub.com** one and link it to the Snowfall
     project;
   - artifact configuration `windows` whose root element is `<zip-file>` (GitHub artifacts are zip files) and which
     signs `Snowfall-*-windows-setup.exe` (Authenticode) and, inside `Snowfall-*-windows-portable.zip`, `snowfall.exe`
     and `snowfall.com`; product name *Snowfall*, version restriction from the file metadata;
   - signing policy `release-signing` with manual approval by tequrity;
   - create an API token for a user with *submitter* rights, add it on GitHub: repository → Settings → Secrets and
     variables → Actions → **New repository secret** `SIGNPATH_API_TOKEN`;
   - note the organization id.
6. **Turn on the CI step**: in `.github/workflows/windows.yml` uncomment the two signing steps, fill in
   `organization-id` (and the slugs if they differ), and make the final upload take the signed files (the
   `output-artifact-directory`). The action is pinned by commit (v3.3); bump it with its commit SHA, never a tag.
   Signing then runs on every Windows build that reaches the step — limit it to the release workflow with
   `if: github.workflow == 'Release packages'` (or an input) so pushes and pull requests do not create signing
   requests.
7. **Release**: tag → `release.yml` → approve the signing request in SignPath → `./snowfall.sh release-files ci`
   (takes the signed files from the run) → publish. Remove the SmartScreen note from the release notes once the
   signed installer has built up reputation.

Free alternative if SignPath declines: none that removes SmartScreen; keep shipping unsigned with the
*More info → Run anyway* note, and the SHA256SUMS (+ its GPG signature) for integrity.
