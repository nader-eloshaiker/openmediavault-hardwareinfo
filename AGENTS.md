# AGENTS.md

openmediavault-hardwareinfo: an OpenMediaVault 8 plugin that shows the hardware of the server under Diagnostics › Hardware: processor, memory modules, integrated graphics, PCIe devices and their links, storage and network controllers, USB, sensors and firmware, with live clock speeds, power, temperatures and throughput, and findings such as a card on too few PCIe lanes. A read-only Python helper (`usr/sbin/hardwareinfo`, stdlib only) collects the facts as JSON; a PHP RPC service (`HardwareInfo`) words them for the YAML workbench pages. The design and the decisions D1-D6 are in [docs/design.md](docs/design.md).

## Rules that always apply

1. **AI attribution is welcome** (owner, 2026-12-17), in the form upstream's AI policy asks for: an `Assisted-by: Claude Code (<model id>)` trailer before `Signed-off-by:` in each commit Claude helped with, and the AI box ticked in pull request templates that have one. No session links or "Generated with" lines. The owner adds the DCO sign-off (`git commit -s`).
2. **No personal data in the repo**: no IP addresses, host names, serial numbers, UUIDs or MAC addresses. Use `NAS_HOST` and "the reference test NAS". Fixtures are recorded with `hardwareinfo record`, which sanitises them; check every new fixture before commit.
3. **Security from day one**: every RPC method calls `validateMethodContext` with `OMV_ROLE_ADMINISTRATOR`; nothing is `OMV_ROLE_EVERYONE` (`tests/test_workbench.py` checks it). The helper runs with `proc_open` and an argv array, so no shell is involved; any future `\OMV\System\Process` call puts every argument through `escapeshellarg()`. Names from hardware and firmware are untrusted text: shown only in `text`, `chip`, `progressBar` or `shapeShifter` cells; every column names a cell template.
4. **Read only**: the helper never changes hardware, never loads a driver (D4: hint only) and never wakes a disk. No `smartctl`, no `hdparm`, never read the `drivetemp` hwmon chip. Only drivers in the Debian kernel; no packaged drivers.
5. **No overlap with hardware-specific plugins**: graphics cards are listed on the PCIe page only (D3; NVIDIA belongs to openmediavault-nvidiamanagement); the QNAP EC chips (`qnap8528`, `qm2`) are hidden when openmediavault-qnap is installed (D2).
6. **Serial numbers and MAC addresses** are hidden unless the setting shows them (D5); the Report page never contains them.
7. **Versions are PEP 440** (`8.0.N`). New config fields need a confdb migration named after the next version (the version in `.release-please-manifest.json` plus one in the last place); release-please makes the version bump. Defaults live only in the datamodel. Never create locale files.
8. **The test NAS is shared and may be mid-change**: read its terminal before typing, start read-only, and ask the owner before installing anything or changing its configuration. Never touch the owner's production NAS beyond read-only use.
9. Run `make test` before every build. The workbench YAML is generated: edit `tools/gen-workbench.py`, run `make workbench`, commit both.
10. **Releases come from release-please** ([docs/releasing.md](docs/releasing.md)). Title every pull request as a conventional commit (`feat:`, `fix(scope):`, `docs:`, `test:`, `ci:`, `chore:` ...): it is squash-merged under that title, and the CI job `pr-title` refuses any other. Only `feat:` and `fix:` (and `perf:`, `revert:`) make a release, and their titles become the release notes, so write them for the NAS owner; give a change that leaves the installed package as it was another type. Never bump the version, write `CHANGELOG.md` or a `debian/changelog` entry, edit `.release-please-manifest.json` or `version.txt`, or push a tag by hand: release-please's pull request `chore: release <version>` carries all of them, and merging it releases, with the owner's OK. CI releases only a tag on a commit of `main`.

## Layout

| Path | What |
|-|-|
| `usr/sbin/hardwareinfo` | the helper: `get [inventory] [live] [findings] [--refresh]`, `record [--live]` |
| `usr/share/openmediavault/engined/rpc/hardwareinfo.inc` | RPC service `HardwareInfo` |
| `usr/share/openmediavault/workbench/` | pages (generated) and dashboard widgets |
| `usr/share/openmediavault/datamodels/`, `confdb/` | the `showserials` setting |
| `tests/` | helper tests on recorded machines (`tests/fixtures/`), PHP tests in `php:8.4-cli` (Docker), workbench checks |
| `tools/` | `gen-workbench.py`, `nas-deploy.sh` |
| `etc/apt/`, `usr/share/keyrings/` | the plugin's signed apt source, its pin (this plugin only) and public key |
| `docs/` | the website (GitHub Pages, `pages.yml`), `install` (one-command installer), `design.md`, `releasing.md` |

## Commands

```sh
make test                      # unit tests; the PHP tests need Docker
make workbench                 # regenerate the workbench YAML
make docker-deb                # build the .deb in Docker (any OS)
make deploy NAS=root@NAS_HOST  # install on a test NAS over SSH (owner's OK first)
```

To record a new machine (read-only), copy `usr/sbin/hardwareinfo` to it and run `python3 hardwareinfo record --live > machine.b64`; decode with `base64 -d | gunzip` into `tests/fixtures/<model>.json`.
