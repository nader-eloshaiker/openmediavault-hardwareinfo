---
title: Hardware information for OpenMediaVault
description: >-
  See what is really inside your OpenMediaVault 8 NAS: the memory in each
  slot, PCIe lanes, disks, network cards and live clock speeds. It tells
  you when something runs slower than it should. Free, read-only, beta.
image: /images/banner.png
---

**Is your NAS running as fast as its parts can?** Install this plugin, and
open **Diagnostics › Hardware**. This is what it found on mine:

![Two warnings and a note: the 10 GbE card uses 1 of its 4 PCIe lanes, and the memory runs at 1866 instead of 2400 MT/s](images/findings.jpg)

A 10 GbE card that can't reach 10 Gb/s, and memory slower than it is rated
for. Neither shows anywhere else in OpenMediaVault.

## What you get

- **Every part, in plain words.** Processor, memory modules slot by slot,
  PCIe cards, disks, network, USB and sensors.
- **How fast each link really is**, and what holds it back.
- **Live clocks, load, temperatures and traffic**, plus dashboard widgets.

![The memory page: four modules with their slot, speed, maker and part number](images/memory.jpg)

![The PCIe page: each card with the link it runs at, the link it could run at, and its slot](images/pcie.jpg)

## Safe to try

It only reads. It changes no settings, loads no drivers and never wakes a
sleeping disk. Serials and MAC addresses stay hidden.

## Install

> **This is a beta.** I tested it on two NAS boxes (AMD Ryzen and Intel
> Celeron) and an Arm virtual machine. If something looks wrong on yours,
> please tell me.

Log in to your NAS as root (keyboard or SSH) and run:

```sh
wget -O - https://nader-eloshaiker.github.io/openmediavault-hardwareinfo/install | bash
```

Then reload OMV in your browser and open **Diagnostics › Hardware**.
Updates show up in **System › Update Management**, like any other plugin.

## Something wrong?

Open the **Report** page, click copy, and paste it into
[this form](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/issues/new?template=hardware.yml).
That's it. Raspberry Pi and other Arm owners: I would love to hear from
you, even if everything looks right. ([More on reporting](reporting.md), or talk to me in the
[forum thread](https://forum.openmediavault.org/index.php?thread/59767-openmediavault-hardwareinfo-see-the-hardware-in-your-nas-pcie-lanes-memory-slots/).)

---

Free and open source (GPL-3.0).
[Source on GitHub](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo).
Also by me: [NVIDIA GPU management](https://nader-eloshaiker.github.io/openmediavault-nvidiamanagement/)
for OpenMediaVault.
