# openmediavault-hardwareinfo: design

Status: **approved** by the owner on 2026-12-24 with the recommended choices for D1-D6. Version 8.0.0 is built and tested on the disposable test VM.

The plugin shows the hardware of the OMV host: what is installed, how fast each part runs, how fast it could run, and live readings that are cheap to take. It works on x86-64 and arm64. It is read-only: it never changes hardware, loads no drivers and wakes no disks.

## 1. Scope

In scope: processor, memory, integrated graphics, buses (PCIe, USB, SATA, NVMe, MMC), storage and network controllers, sensors, power, firmware and board, other devices, and the "bottleneck" view that links them.

Out of scope, because another plugin or OMV itself owns it:

| Area | Owner | What this plugin does instead |
|-|-|-|
| NVIDIA cards (live data, driver) | openmediavault-nvidiamanagement | List the card as a PCIe device only (name, slot, link). Link to System › NVIDIA GPU. |
| Disk SMART, disk temperature, disk health | OMV core (Storage › S.M.A.R.T.) | Show only which controller and port each disk is on, and the link speed. |
| CPU usage, memory usage, load, uptime gauges | OMV core dashboard | No duplicate gauges. Per-core usage appears only next to per-core frequency. |
| History graphs | OMV core (Diagnostics › Performance statistics) | None in phase 1. |
| QNAP fans, QNAP temperature chips (`qnap8528`, `qm2`), bays, LCD | openmediavault-qnap | Hide those chips when that plugin is installed; one line links to it (decision D2). |
| UPS and batteries | openmediavault-nut | Nothing. |
| Drivers | Debian | Use only what the Debian kernel already has. Never load a module. |

## 2. Facts from the three test machines (read-only, 2026-12-24)

| | TS-877, Ryzen 7 2700 (x86-64, AMD) | TS-253D, Celeron J4125 (x86-64, Intel) | Arm test VM (arm64) |
|-|-|-|-|
| CPU | Ryzen 7 2700, 8C/16T, 1.55 to 3.2 GHz (boost 4.1), `acpi-cpufreq` | Celeron J4125, 4C/4T, 0.8 to 2.7 GHz, `intel_cpufreq` passive | QEMU virt, 2 cores, no cpufreq |
| Memory | 4 x 16 GB DDR4, rated 2400, **runs at 1866 MT/s** | 2 x 16 GB DDR4 SODIMM at 2400 (one module is a 3200 part) | 4 GB, no SMBIOS memory data |
| SPD (`ee1004`) | 4 EEPROMs, readable, DDR4 | 1 of 2 EEPROMs visible | none |
| iGPU | none (NVIDIA card only) | UHD 600, `i915`: frequency 100 to 750 MHz, RC6 residency readable | none |
| Sensors | `k10temp` only (+ `qnap8528`) | `coretemp`, `acpitz`, 2 x `nvme`, `qnap8528`, `qm2` | none |
| Power (RAPL) | package, core | package, core, uncore (iGPU), dram | none |
| PCIe finding | **X550 10 GbE (2 ports) trained at Gen3 x1 of x4: ceiling 7.9 Gb/s for 2 x 10 Gb/s** | 2 x 970 EVO Plus (Gen3 x4) run at Gen2 x4 behind the QM2's ASM1812 switch; both share one Gen2 x4 uplink | virtio only |
| SATA | 8 links at 6.0 Gbps on 4 controllers (3 x ASM1062 at Gen2 x2) | 2 links at 6.0 Gbps | none |
| USB | 2 sticks, one at 480 Mb/s, one at 5 Gb/s | ASM1153 USB-SATA bridge, UAS, 5 Gb/s | QEMU devices |
| ZFS ARC | 35 GB of 64 GB RAM | 22 MB | none |
| IOMMU | AMD-Vi on | VT-d on | none |
| Tools present | dmidecode, pciutils, usbutils, ethtool | same + lm-sensors | pciutils, ethtool; **no dmidecode, no usbutils** |
| SMBIOS board | "Default string" (QNAP leaves it empty) | "Default string" | QEMU |

Lessons: placeholder strings such as "Default string" must be hidden; an idle GPU at 2.5 GT/s is normal and must not be flagged; reading all hwmon sensors takes 20 to 50 ms.

## 3. What the plugin shows, by page

Menu: **Diagnostics › Hardware** (decision D1). One tab per group. A tab with no data is hidden (for example Graphics on the Ryzen machine).

### 3.1 Overview

- Machine: maker and model (SMBIOS, or the device-tree model on ARM boards), or "Virtual machine (QEMU)".
- One line each: processor, memory, graphics, storage controllers, network adapters, firmware.
- **Findings**: a short list with a level (information, warning). Each finding says what, why it matters, and the number. Examples:
  - "Intel X550 runs on 1 of 4 PCIe lanes. Its ceiling is 7.9 Gb/s, less than one 10 Gb/s port." (warning)
  - "Memory runs at 1866 MT/s. The modules are rated for 2400 MT/s." (information)
  - "Two NVMe drives share one PCIe 2.0 x4 link (2 GB/s)." (information)
  - "ECC errors were corrected since boot: 3." (warning)
  - "The CPU was throttled for heat since boot: 12 times." (warning)
  - "Under-voltage was detected." (ARM boards, warning)
  - "Single-channel memory." (information)
- Copy report: a plain-text report for forum posts, with serial numbers and MAC addresses removed.

### 3.2 Processor

Static:
- Model, vendor, family/model/stepping, microcode, socket.
- Cores, threads, sockets; hybrid split (performance and efficiency cores on Intel 12th gen and later); clusters on ARM (big.LITTLE, per cpufreq policy).
- ARM: core type per cluster from MIDR (for example Cortex-A76).
- Frequencies: minimum, base, maximum, boost on or off; external clock (SMBIOS).
- Frequency driver, governor, energy-performance preference.
- Caches: L1d, L1i, L2, L3, and which cores share them.
- Features in plain words: virtualization (VT-x, AMD-V), IOMMU on or off, AES, SHA, AVX2, AVX-512, ARM crypto, SVE.
- Security mitigations (collapsed list from `/sys/devices/system/cpu/vulnerabilities`).

Live (polled only while the page is open):
- Per core: frequency (bar against the maximum), usage, temperature where the sensor is per core.
- Package temperature, package power in watts (RAPL), core power.
- Idle states: share of time in each C-state.
- Thermal throttle counts (Intel).
- Pressure (PSI): share of time tasks waited for CPU, memory, I/O.

### 3.3 Memory

Static:
- Total, slots used of slots present, maximum capacity (SMBIOS), ECC type.
- Per module: slot, size, type (DDR4, DDR5, LPDDR), form factor, rated speed, configured speed, voltage, rank, maker, part number.
- From SPD (where `ee1004` or `spd5118` already exposes it, read-only): JEDEC speed bins, XMP or EXPO profile, timings (CL-tRCD-tRP-tRAS), manufacture week and year, die density.
- Channels (from bank locators) and theoretical peak bandwidth (channels x MT/s x 8 bytes), when the layout is known. Live memory bandwidth is **not** possible without perf counters that these CPUs do not expose; the page says so.
- ECC: corrected and uncorrected error counts per memory controller (EDAC), when an EDAC driver is loaded.
- ARM: total only, plus the DDR frequency where the SoC has a devfreq memory controller (Rockchip `dmc`).

Live:
- Use: programs, page cache, ZFS cache (ARC), kernel (slab), swap. The ARC line is needed: without it a ZFS NAS looks full.
- DRAM power (RAPL `dram`, on Intel).
- DIMM temperature (`spd5118` on DDR5, `jc42` where loaded).

### 3.4 Graphics (integrated only)

Shown only for a GPU inside the CPU or SoC. Discrete cards appear only on the PCIe tab (decision D3).

- Intel (`i915`): model, driver, current, actual, minimum, maximum and boost frequency; awake share from the change in RC6 residency over the live interval (not a busy share: a program that holds the GPU open keeps it awake; no total since boot, as the gen9 counter wraps about every 1.5 hours unseen); connected display outputs; render node present ("hardware video transcoding available").
- Intel (`xe`, newer chips): the same values from the `xe` sysfs files.
- AMD APU (`amdgpu`): busy share, shader and memory clock levels, temperature, power, shared memory size.
- ARM (`panfrost`, `panthor`, `lima`, `v3d`): model and frequency from devfreq, load where devfreq reports it.
- Video codecs only if `vainfo` is installed (Suggests, not Depends).
- iGPU power: RAPL `uncore` on Intel.

### 3.5 PCIe and expansion

- Every PCIe device: name, class, vendor and device ID, driver.
- Link: current speed and width, maximum speed and width, usable bandwidth after encoding (for example "Gen3 x1 = 985 MB/s"), and the narrowest link on the path to the CPU.
- Slot it sits in (SMBIOS type 9: designation, size, in use).
- PCIe switches and bridges shown as the parent of the devices behind them (indented path column).
- Flags: width lower than both ends support (warning); speed lower than capable (information only, because idle devices slow down on purpose).

### 3.6 Storage controllers

- Controllers: SATA (AHCI), NVMe, SAS HBA, USB bridges; chip name, driver, PCIe link.
- SATA ports: link speed (1.5, 3.0, 6.0 Gbps), the disk on it (name only, links to OMV's disk page), the controller's PCIe ceiling shared by its ports.
- NVMe: model, firmware, PCIe link against the drive's own capability, temperature (hwmon `nvme`).
- USB storage: bridge chip, `uas` or `usb-storage`, USB speed.
- MMC and eMMC: name, type, manufacture date, bus mode where readable.
- Live: throughput per disk (`/proc/diskstats`) against the link ceiling. No SMART, no `hdparm`.

### 3.7 Network adapters

- Chip, driver, firmware, PCIe link and its ceiling, port count.
- Link: speed and duplex now, fastest speed supported, Wake-on-LAN supported and set, MTU.
- Live: receive and send throughput against the link speed and the PCIe ceiling.
- Wi-Fi and Bluetooth adapters, if present: chip and driver only.

### 3.8 USB

- Controllers: xHCI or EHCI, USB version, PCIe link.
- Devices as a tree by port: name, class, speed (480 Mb/s, 5, 10, 20 Gb/s), driver, power use.
- Thunderbolt and USB4 domains, if present.

### 3.9 Sensors

- All hwmon chips and thermal zones, grouped by part: CPU, chipset, ACPI, NVMe, memory, graphics, board (Super I/O, only if its driver already loaded), ARM SoC zones.
- Each reading: label, value, high and critical limits from the chip; fans in RPM and PWM duty; voltages; power.
- Not read: `drivetemp` (it sends commands to disks and can wake them; this would break openmediavault-spindown), NVIDIA (other plugin), QNAP chips when openmediavault-qnap is installed (D2).
- Hint when the board has a Super I/O chip whose in-tree driver is not loaded. The plugin does not load it (D4).

### 3.10 System and firmware

- Board and chassis maker, model, version (placeholder text hidden).
- BIOS or UEFI: vendor, version, date, SMBIOS version; boot mode (UEFI or legacy); Secure Boot on or off.
- TPM present and version; watchdog chip; RTC; IPMI/BMC present; Intel ME or AMD PSP present.
- Virtualization: bare metal or which hypervisor.
- ARM: device-tree model and compatible strings, SoC.
- Serial numbers and UUIDs hidden by default (D5).

### 3.11 Other devices

- Audio, SD and MMC hosts, serial ports, encryption engines, other PCI and platform devices that fit no tab above.

## 4. Dashboard widgets

Admin only, polled only while the dashboard is open.

1. Hardware summary (text): machine, CPU, memory, iGPU.
2. CPU frequency per core (bars).
3. CPU package power and temperature (two gauges).
4. Integrated GPU in use (gauge: busy where the driver counts it, awake on Intel), only when one exists.
5. Findings (list), so a bottleneck is seen without opening the page.
6. Live charts of the last five minutes (OMV 8.10 `livechart`): processor temperature, processor power, integrated GPU in use. They read the same `getGauges` call as the gauges.

The widgets use OMV 8.10's `dataSource` key, so the package depends on openmediavault 8.10.0 or later. Widget ids never change: the classic UI and Atrium UI keep the user's choice by id.

## 5. Architecture

- **No daemon** in phase 1. The RPC service `HardwareInfo` (PHP, engined, root) calls a Python 3 helper `omv-hwinfo` (standard library only) with an argv array, `LC_ALL=C`, a timeout and an output cap.
- `omv-hwinfo inventory`: the slow, static data (dmidecode, lspci, SPD, ethtool). Cached in `/run/omv-hwinfo/inventory.json`, rebuilt at boot, by the Refresh button, and when the USB or PCI device list changes.
- `omv-hwinfo live`: the fast sysfs reads. Rates (power, usage, throughput, idle residency) come from the difference to the last sample, kept in `/run/omv-hwinfo/`. A first call takes two samples 250 ms apart.
- Nothing runs when nobody looks at the page or the dashboard.
- Root is needed for dmidecode and RAPL. RAPL stays root-only on purpose (it is a side channel); the plugin does not change its permissions.
- Security as in the sibling plugins: every method `OMV_ROLE_ADMINISTRATOR`; every datatable column names a cell template, device names from hardware use `text`; no user input reaches a shell; `escapeshellarg()` on every argument.
- Packaging: `Depends: openmediavault (>= 8.10.0), python3, dmidecode, pciutils, usbutils, ethtool`. `Suggests: vainfo`. All in Debian main. `Architecture: all`.
- Tests: unit tests on sanitised sysfs and tool output from the two reference NAS and the Arm test VM; fixtures without serials or MACs.

## 6. Open decisions

| # | Question | Recommendation |
|-|-|-|
| D1 | Menu place | Diagnostics › Hardware (read-only information, next to System Information) |
| D2 | QNAP chips and the QNAP plugin's "Processor and memory" and "Expansion" tabs | Hide `qnap8528` and `qm2` here when openmediavault-qnap is installed; keep the QNAP tabs for now |
| D3 | Discrete AMD and Intel cards (not NVIDIA) | List on the PCIe tab only, as the brief says; live data later if asked |
| D4 | In-tree sensor modules that are not loaded | Show a hint only; never load them |
| D5 | Serial numbers | Hidden; a setting shows them |
| D6 | ARM test hardware | The VM is not a real board. A Raspberry Pi 4/5 or an RK3588 board is needed for the device-tree, devfreq and under-voltage parts |
