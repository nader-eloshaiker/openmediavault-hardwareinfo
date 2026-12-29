# Releasing

Maintainer notes; excluded from the website.

Releases come from `main` through release-please (owner, 2026-12-29).

1. **Title every pull request as a conventional commit.** It is
   squash-merged under its title, and release-please reads that title;
   the CI job `pr-title` refuses any other.
   - `feat:` and `fix:` make a release, and their titles are its notes:
     the `debian/changelog` entry. Use them only for changes to files the plugin installs, and write them
     for the NAS owner.
   - `docs:`, `test:`, `build:`, `ci:`, `refactor:`, `style:` and `chore:`
     make no release.
2. **release-please keeps the release pull request.** After each push to
   `main`, `release-please.yml` opens or updates `chore: release 8.0.N`.
   Every release raises the last number by one. It holds the version
   (`.release-please-manifest.json`, `version.txt`), the notes
   (`CHANGELOG.md`) and the `debian/changelog` entry, which the workflow
   writes on the pull request's branch with `tools/release-changelog.py`,
   dated never earlier than the entry before it. Edit the entry's words
   on that branch just before merging if they need it: release-please
   rewrites the branch whenever `main` moves.
3. **Merge the release pull request.** release-please tags the merge
   commit `v8.0.N` and creates a **draft** release. The tag's CI run
   checks the tag against `debian/changelog`, builds the package, adds it
   to the draft and publishes it. If that run does not start, run
   `gh workflow run ci.yml --ref v8.0.N`.

release-please runs with the secret `RELEASE_PLEASE_TOKEN`, a
fine-grained personal access token of the owner with **Contents** and
**Pull requests** set to read and write on this repository. The workflow
token cannot do it: a pull request it opens runs no checks, so `build`
never passes, and only an admin may create a `v*` tag (ruleset "release
tags"). Without the secret the workflow does nothing, and a tag pushed by
an admin still releases as before; then set
`.release-please-manifest.json` to that version in the next pull request.

A release is made only from a commit on main. The release job stops on a tag
anywhere else, and Pages signs a release only if its tag is on main and CI
uploaded every file. So even this token, which acts as an admin, cannot get
its own code released or signed. The token has no expiry date: these checks,
not an expiry, limit what a stolen token can do.

A pull request that adds a config field brings its confdb migration,
named after the next version (the manifest's version plus one in the
last place). Before merging the release pull request: `make test`,
`make docker-deb`, and install its build on a test NAS to check the
pages. While `PRERELEASE: 'true'` is set in `ci.yml`, the release is a
pre-release with "(beta)" in its title.

The release job starts `pages.yml` on `main` with its run ID. Pages
rebuilds the website and the signed apt repository from that run's
artifact, and signs the packages only if they match the SHA-256 GitHub
recorded for the release assets. Check that
<https://nader-eloshaiker.github.io/openmediavault-hardwareinfo/apt/Packages>
lists the new version a few minutes later.

Installed boxes see the new version in **System › Update Management**
only if its version is higher than the installed one: a rebuilt package
with the same version never reaches them.

## apt repository

- The package ships `/etc/apt/sources.list.d/omv-hardwareinfo.sources`
  (a conffile), the public key `/usr/share/keyrings/omv-hardwareinfo.asc`
  and `/etc/apt/preferences.d/omv-hardwareinfo.pref`, which pins the
  repository (Release `Origin: openmediavault-hardwareinfo`) to this
  plugin only (priority 500) and every other package to -1.
- `docs/install` (published at `/install`) copies the same three files
  from the site's `apt/` folder, then installs the plugin from the
  repository. It counts nothing.
- Pages picks the newest release including pre-releases (`gh release
  list`), because "latest" skips pre-releases.

**Signing key**: ed25519, fingerprint `AD41 B36B 33E9 D4CC E632  3248 909F E3B3 CAB9 59E0`, no expiry.
The private key is only in the `APT_SIGNING_KEY` secret of the
`apt-signing` environment (only `main` may use it) and in the
maintainer's offline backup. Losing it means a new key, and every
install would have to replace the keyring by hand before it sees another
update, so keep the backup.
