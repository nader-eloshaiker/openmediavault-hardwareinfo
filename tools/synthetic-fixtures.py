#!/usr/bin/env python3
"""Builds tests/fixtures/synthetic-*.json: Arm boards made from the
recorded Arm VM (qemu-arm64.json) plus the sysfs files that the forum
testers' screenshots show. They stand in for real recordings until the
owners of such boards send one (`hardwareinfo record --live`); replace a
synthetic fixture with the real one then.

Run: python3 tools/synthetic-fixtures.py
"""

import base64
import copy
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIXTURES = os.path.join(ROOT, "tests", "fixtures")
CPU = "/sys/devices/system/cpu"
DT = "/sys/firmware/devicetree/base"


def b64(data):
    return {"b64": base64.b64encode(data).decode()}


def cells(*values):
    return b"".join(v.to_bytes(4, "big") for v in values)


def lscpu(arch, model=None):
    fields = [{"field": "Architecture:", "data": arch}]
    if model:
        fields.append({"field": "Model name:", "data": model})
    return json.dumps({"lscpu": fields})


def board(note, n_cpus):
    with open(os.path.join(FIXTURES, "qemu-arm64.json")) as f:
        d = json.load(f)
    d = copy.deepcopy(d)
    d["_note"] = note
    files = d["files"]
    for key in [k for k in files if "/regs/identification/" in k or
                k.startswith("/sys/class/dmi/") or k.startswith("/sys/firmware/efi")]:
        del files[key]
    online = "0-%d\n" % (n_cpus - 1)
    files[CPU + "/online"] = [online]
    for n in range(n_cpus):
        topo = "%s/cpu%d/topology/" % (CPU, n)
        files[topo + "physical_package_id"] = ["0\n"]
        files[topo + "core_id"] = ["%d\n" % n]
        files[topo + "cluster_id"] = ["%d\n" % (n // 4)]
    d["isdir"]["/sys/firmware/efi"] = False
    d["cmds"]["systemd-detect-virt"] = [[1, "none\n"]]
    d["cmds"]["dmidecode -t 0,1,2,3,4,9,16,17"] = [[0, "# No SMBIOS nor DMI entry point found, sorry.\n"]]
    return d


def rk3588():
    """Like the FriendlyElec CM3588 NAS (vendor kernel 6.1): lscpu names
    only the first cluster, the GPU uses the vendor Mali driver, the
    display controller has a render node, and there is an NPU."""
    d = board("Synthetic: an RK3588 board like the FriendlyElec CM3588 NAS. "
              "Made by tools/synthetic-fixtures.py, not recorded.", 8)
    f, dirs, real, links = d["files"], d["dirs"], d["real"], d["links"]
    for n in range(8):
        midr = "0x00000000412fd050\n" if n < 4 else "0x00000000414fd0b0\n"
        f["%s/cpu%d/regs/identification/midr_el1" % (CPU, n)] = [midr]
    d["cmds"]["lscpu -J"] = [[0, lscpu("aarch64", "Cortex-A55")]]
    f[DT + "/model"] = ["FriendlyElec CM3588\x00"]
    f[DT + "/compatible"] = ["friendlyelec,cm3588-nas\x00rockchip,rk3588\x00"]
    f[DT + "/chosen/u-boot,version"] = ["2017.09-g5f53abfa1e-230926\x00"]
    f[DT + "/#address-cells"] = [b64(cells(2))]
    f[DT + "/#size-cells"] = [b64(cells(2))]
    # 8 GiB in two ranges around the I/O hole.
    f[DT + "/memory@0/reg"] = [b64(cells(0, 0, 0, 0xf0000000, 1, 0, 1, 0x10000000))]
    f[DT + "/memory@0/device_type"] = ["memory\x00"]
    dirs[DT] = ["#address-cells", "#size-cells", "chosen", "compatible", "cpus",
                "memory@0", "model"]
    dirs["/sys/class/drm"] = ["card0", "card0-HDMI-A-1", "card1", "renderD128", "version"]
    real["/sys/class/drm/card0/device"] = "/sys/devices/platform/display-subsystem"
    real["/sys/class/drm/renderD128/device"] = "/sys/devices/platform/display-subsystem"
    real["/sys/class/drm/card1/device"] = "/sys/devices/platform/fdab0000.npu"
    links["/sys/class/drm/card0/device/driver"] = "../../../bus/platform/drivers/rockchip-drm"
    links["/sys/class/drm/card1/device/driver"] = "../../../bus/platform/drivers/RKNPU"
    f["/sys/class/drm/card0/device/of_node/name"] = ["display-subsystem\x00"]
    f["/sys/class/drm/card0/device/of_node/compatible"] = ["rockchip,display-subsystem\x00"]
    f["/sys/class/drm/card0-HDMI-A-1/status"] = ["disconnected\n"]
    f["/sys/class/drm/card1/device/of_node/name"] = ["npu\x00"]
    f["/sys/class/drm/card1/device/of_node/compatible"] = ["rockchip,rk3588-rknpu\x00"]
    dirs["/sys/class/misc"] = ["mali0", "watchdog"]
    gpu = "/sys/devices/platform/fb000000.gpu"
    real["/sys/class/misc/mali0/device"] = gpu
    links[gpu + "/driver"] = "../../../bus/platform/drivers/mali"
    f[gpu + "/gpuinfo"] = ["Mali-G610 4 cores r0p0 0xA867\n"]
    f[gpu + "/of_node/compatible"] = ["arm,mali-bifrost\x00"]
    dirs["/sys/class/devfreq"] = ["dmc", "fb000000.gpu"]
    real["/sys/class/devfreq/fb000000.gpu/device"] = gpu
    real["/sys/class/devfreq/dmc/device"] = "/sys/devices/platform/dmc"
    f["/sys/class/devfreq/fb000000.gpu/min_freq"] = ["300000000\n"]
    f["/sys/class/devfreq/fb000000.gpu/max_freq"] = ["1000000000\n"]
    f["/sys/class/devfreq/fb000000.gpu/cur_freq"] = ["300000000\n"]
    f["/sys/class/devfreq/fb000000.gpu/load"] = ["0@300000000Hz\n"]
    f["/sys/class/devfreq/dmc/max_freq"] = ["2112000000\n"]
    f["/sys/class/devfreq/dmc/cur_freq"] = ["528000000\n"]
    return d


def odroid_hc4_armhf():
    """Like the Odroid HC4 report: a 32-bit kernel, so no ID registers in
    sysfs and a generic "ARMv8 Processor" name; panfrost for the GPU; the
    memory temperature from a thermal zone with a hwmon device."""
    d = board("Synthetic: an Amlogic S905X3 board like the Odroid HC4, "
              "32-bit kernel. Made by tools/synthetic-fixtures.py, not recorded.", 4)
    f, dirs, real, links = d["files"], d["dirs"], d["real"], d["links"]
    f["/proc/cpuinfo"] = ["".join(
        "processor\t: %d\nmodel name\t: ARMv8 Processor rev 0 (v8l)\n"
        "BogoMIPS\t: 48.00\nFeatures\t: half thumb fastmult vfp edsp neon vfpv3 "
        "tls vfpv4 idiva idivt lpae evtstrm aes pmull sha1 sha2 crc32\n"
        "CPU implementer\t: 0x41\nCPU architecture: 8\nCPU variant\t: 0x2\n"
        "CPU part\t: 0xd05\nCPU revision\t: 0\n\n" % n for n in range(4))]
    d["cmds"]["lscpu -J"] = [[0, lscpu("armv8l")]]
    f[DT + "/model"] = ["Hardkernel ODROID-HC4\x00"]
    f[DT + "/compatible"] = ["hardkernel,odroid-hc4\x00amlogic,sm1\x00"]
    f[DT + "/chosen/u-boot,version"] = ["2024.04-armbian-2024.04-S2504\x00"]
    f[DT + "/#address-cells"] = [b64(cells(2))]
    f[DT + "/#size-cells"] = [b64(cells(2))]
    # A 4 GB board: the device tree shows only what is below the SoC's
    # device addresses, about 3.8 GiB.
    f[DT + "/memory@0/reg"] = [b64(cells(0, 0, 0, 0xf0800000))]
    f[DT + "/memory@0/device_type"] = ["memory\x00"]
    dirs[DT] = ["#address-cells", "#size-cells", "chosen", "compatible", "cpus",
                "memory@0", "model"]
    f["/sys/bus/usb/devices/usb2/maxchild"] = ["1\n"]
    dirs["/sys/class/drm"] = ["card0", "renderD128", "version"]
    dev = "/sys/devices/platform/soc/ffe40000.bus/ffe40000.gpu"
    real["/sys/class/drm/card0/device"] = dev
    real["/sys/class/drm/renderD128/device"] = dev
    links["/sys/class/drm/card0/device/driver"] = "../../../../bus/platform/drivers/panfrost"
    f["/sys/class/drm/card0/device/of_node/name"] = ["gpu\x00"]
    f["/sys/class/drm/card0/device/of_node/compatible"] = [
        "amlogic,meson-g12a-mali\x00arm,mali-bifrost\x00"]
    dirs["/sys/class/hwmon"] = ["hwmon0", "hwmon1"]
    for hw, chip, zone, temp in (("hwmon0", "cpu_thermal", "thermal_zone0", "48500"),
                                 ("hwmon1", "ddr_thermal", "thermal_zone1", "50700")):
        d["exists"]["/sys/class/hwmon/%s/device" % hw] = True
        real["/sys/class/hwmon/%s/device" % hw] = "/sys/devices/virtual/thermal/" + zone
        dirs["/sys/class/hwmon/" + hw] = ["device", "name", "temp1_input"]
        f["/sys/class/hwmon/%s/name" % hw] = [chip + "\n"]
        f["/sys/class/hwmon/%s/temp1_input" % hw] = [temp + "\n"]
    return d


def main():
    for name, build in (("synthetic-rk3588", rk3588),
                        ("synthetic-odroid-hc4-armhf", odroid_hc4_armhf)):
        path = os.path.join(FIXTURES, name + ".json")
        with open(path, "w") as f:
            json.dump(build(), f, indent=1, sort_keys=True)
            f.write("\n")
        print(path)


if __name__ == "__main__":
    main()
