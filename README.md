# openmediavault-hardwareinfo

**[Website](https://nader-eloshaiker.github.io/openmediavault-hardwareinfo/)** · [Download](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/releases) · [Report wrong hardware](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/issues/new?template=hardware.yml) · [Forum thread](https://forum.openmediavault.org/index.php?thread/59767-openmediavault-hardwareinfo-see-the-hardware-in-your-nas-pcie-lanes-memory-slots/)

An OpenMediaVault 8 plugin that shows the hardware of your server under **Diagnostics › Hardware**: what is installed, how it is connected, how fast it runs, and what holds it back.

> [!WARNING]
> **This is a beta.** I tested it on two x86-64 NAS models (an AMD Ryzen 7 2700 and an Intel Celeron J4125 machine) and an Arm virtual machine. Forum testers have since tried it on a few more machines, Arm boards included. Some values can be wrong or missing on your hardware. If you see one, please [report it](#report-wrong-hardware): that is how the plugin gets better.

> [!NOTE]
> **The plugin only reads.** It changes no hardware setting, loads no driver, and never sends a command to a disk, so it does not wake sleeping disks (no SMART, no `hdparm`). It uses only the drivers that come with the Debian kernel.

![Diagnostics › Hardware › Overview › Findings: a 10 GbE card on 1 of its 4 PCIe lanes, and memory below its rated speed](docs/images/findings.jpg)

## What it shows

- **Overview**: the machine at a glance, and findings: a card on too few PCIe lanes, a network card that its PCIe link holds back, NVMe drives behind a slow bridge, memory below its rated speed, ECC errors, heat throttling.
- **Processor**: model, cores, clock range, caches, features, CPU flaws; live clock and load per CPU, temperature, power (RAPL) and idle states.
- **Memory**: the module in each slot with its size, maker, part number, rated speed and timings (from the SPD chip where the kernel exposes it), ECC, theoretical bandwidth; live use.
- **Graphics**: the integrated GPU (Intel, AMD, Arm): driver, render device, clock, load and power. Graphics cards are only listed on the PCIe page; NVIDIA cards belong to [openmediavault-nvidiamanagement](https://github.com/nader-eloshaiker/openmediavault-nvidiamanagement).
- **PCIe**: every device with its link now and its best link, the slot, and the slowest link on its path to the processor.
- **Storage**, **Network**, **USB**: controllers, disks and adapters, how they connect and how fast, with live throughput against the link.
- **Sensors**, **System**, **Other devices**, and a **Report** page with a plain-text copy of everything, for an issue or a forum post.
- Dashboard widgets: summary, clock per CPU, processor temperature and power, integrated graphics, findings, and live charts of the temperature, power and graphics over the last five minutes.

Serials and MAC addresses are hidden unless you turn them on in **Settings**. The Report page never contains them.

| Memory modules | PCIe links |
|-|-|
| ![Memory modules in each slot](docs/images/memory.jpg) | ![PCIe devices and their links](docs/images/pcie.jpg) |
| **Storage** | **Processor, live** |
| ![Disks, their ports and links](docs/images/storage.jpg) | ![Clock and load of each CPU](docs/images/processor-live.jpg) |

## Install

The beta is not in OMV-Extras yet. Log in to the NAS as root (at its keyboard, or with `ssh root@NAS_ADDRESS`) and run:

```sh
wget -O - https://nader-eloshaiker.github.io/openmediavault-hardwareinfo/install | bash
```

Then reload the OMV web interface in your browser, and open **Diagnostics › Hardware**.

The script adds the plugin's signed package repository and installs the plugin from it, so new versions show up in **System › Update Management**. The repository is pinned: apt takes only this plugin from it, never another package. The script sends nothing anywhere. To remove the plugin, select it in **System › Plugins** and click **Remove**.

The plugin needs OpenMediaVault 8.10 or later. It also installs `pciutils`, `usbutils`, `ethtool` and `dmidecode` from Debian, if they are not there.

To install by hand instead, download the `.deb` from the [releases page](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/releases) and run `apt install ./openmediavault-hardwareinfo_<version>_all.deb` as root; the package adds the same repository. To check the download, also get `SHA256SUMS` from the release, and run `sha256sum -c --ignore-missing SHA256SUMS` in the same folder. With the GitHub CLI, `gh attestation verify openmediavault-hardwareinfo_<version>_all.deb --repo nader-eloshaiker/openmediavault-hardwareinfo` also checks that this repository's release workflow built the file.

## Report wrong hardware

1. Open **Diagnostics › Hardware › Report**, and click the copy button.
2. Open the [hardware report form](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/issues/new?template=hardware.yml), and paste the report.
3. Tell what is wrong, and what the correct value is.

The report leaves out serials and MAC addresses. More detail, and a full recording for difficult cases, is in [docs/reporting.md](docs/reporting.md). Reports from Arm boards (Raspberry Pi, Rockchip, Amlogic and others) are especially welcome, also when everything looks right.

For an install problem or a page error, use the [problem form](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/issues/new?template=bug_report.yml). For a security problem, see [SECURITY.md](SECURITY.md).

## Build

```sh
make test
make docker-deb   # dist/openmediavault-hardwareinfo_<version>_all.deb
```

The design and its decisions are in [docs/design.md](docs/design.md). To help, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE).
