# Releasing

Maintainer notes; excluded from the website.

1. Add a `debian/changelog` entry with the new version (PEP 440,
   `8.0.N`), and a confdb migration if a config field was added.
2. `make test`, `make docker-deb`, install on a test NAS and check the pages.
3. Merge to `main` through a pull request, then
   `git tag -a v<version> -m "..." && git push origin v<version>`.
4. CI checks that the tag matches `debian/changelog`, builds, and
   publishes the GitHub release with the `.deb`, `SHA256SUMS` and a build
   attestation. While `PRERELEASE: 'true'` is set in `ci.yml`, the release
   is a pre-release with "(beta)" in its title.
5. The release job starts `pages.yml` on `main` with its run ID. Pages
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
