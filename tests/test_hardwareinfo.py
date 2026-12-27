"""Tests for usr/sbin/hardwareinfo, replayed from recorded fixtures.

The fixtures in tests/fixtures/ were made with `hardwareinfo record --live`
on real machines; serial numbers, UUIDs and MAC addresses are blanked.
"""

import glob
import importlib.machinery
import importlib.util
import json
import os
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIXTURES = os.path.join(ROOT, "tests", "fixtures")


def load():
    path = os.path.join(ROOT, "usr", "sbin", "hardwareinfo")
    loader = importlib.machinery.SourceFileLoader("hardwareinfo", path)
    spec = importlib.util.spec_from_loader("hardwareinfo", loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


hw = load()


def fixture(name):
    with open(os.path.join(FIXTURES, name + ".json")) as f:
        return hw.Replay(json.load(f))


def run(name):
    env = fixture(name)
    inv = hw.inventory(env, refresh=True, cache=False)
    lv = hw.live(env, inv, cache=False)
    return inv, lv, hw.findings(inv, lv)


def codes(found):
    return [f["code"] for f in found]


def ddr4_spd():
    b = bytearray(512)
    b[2], b[3], b[4], b[6], b[11], b[12], b[13] = 0x0C, 0x02, 0x45, 0, 3, 0x09, 3
    b[18], b[125] = 7, 0xD6           # 875 - 42 = 833 ps: DDR4-2400
    b[24], b[123] = 0x71, 0x23        # 14125 + 35 = 14160 ps: CL17
    b[25], b[122] = 0x71, 0x23
    b[26], b[121] = 0x71, 0x23
    b[27], b[28] = 0x01, 0x10         # tRAS 272 * 125 = 34000 ps
    b[320], b[321] = 0x85, 0x9B       # Crucial
    b[323], b[324] = 0x19, 0x14       # 2019, week 14
    b[329:349] = b"CT16G4DFD824A.C16FE "
    return bytes(b)


class Parsers(unittest.TestCase):

    def test_placeholders(self):
        for text in ("Default string", "To be filled by O.E.M.", "  ", "-",
                     "0000000", None, "Not Specified"):
            self.assertIsNone(hw.clean(text), text)
        self.assertEqual(hw.clean(" QNAP "), "QNAP")

    def test_dmidecode(self):
        text = ("# dmidecode 3.6\nSMBIOS 3.1.1 present.\n\n"
                "Handle 0x0011, DMI type 17, 92 bytes\nMemory Device\n"
                "\tSize: 16 GB\n\tLocator: DIMM 0\n\tBank Locator: P0 CHANNEL A\n"
                "\tSpeed: 2400 MT/s\n\tConfigured Memory Speed: 1866 MT/s\n"
                "\tPart Number: CT16G4DFD824A.C16FE\n\n"
                "Handle 0x0012, DMI type 17, 92 bytes\nMemory Device\n"
                "\tSize: No Module Installed\n\tLocator: DIMM 1\n\n"
                "Handle 0x0000, DMI type 0, 26 bytes\nBIOS Information\n"
                "\tVendor: American Megatrends Inc.\n\tCharacteristics:\n"
                "\t\tPCI is supported\n\t\tUEFI is supported\n")
        version, records = hw.parse_dmidecode(text)
        self.assertEqual(version, "3.1.1")
        self.assertEqual([r["_type"] for r in records], [17, 17, 0])
        self.assertEqual(records[2]["Characteristics[]"],
                         ["PCI is supported", "UEFI is supported"])
        mem = hw.collect_memory(hw.Replay({"files": {}, "dirs": {}, "links": {},
                                           "real": {}, "exists": {}, "isdir": {},
                                           "cmds": {}}), records)
        self.assertEqual(mem["modules"][0]["size_mb"], 16384)
        self.assertEqual(mem["modules"][0]["configured_speed"], 1866)
        self.assertIsNone(mem["modules"][1]["size_mb"])
        self.assertEqual(mem["channels"], 1)

    def test_spd_ddr4(self):
        spd = hw.decode_spd(ddr4_spd())
        self.assertEqual(spd["type"], "DDR4")
        self.assertEqual(spd["speed"], 2400)
        self.assertEqual((spd["cl"], spd["trcd"], spd["trp"]), (17, 17, 17))
        self.assertEqual(spd["tras"], 41)
        self.assertEqual(spd["size_mb"], 16384)
        self.assertEqual(spd["ranks"], 2)
        self.assertEqual(spd["maker"], "Crucial")
        self.assertEqual(spd["part"], "CT16G4DFD824A.C16FE")
        self.assertEqual(spd["date"], "2019-W14")
        self.assertEqual(spd["module"], "UDIMM")
        self.assertFalse(spd["ecc"])

    def test_spd_other(self):
        self.assertIsNone(hw.decode_spd(b"\x00" * 512))
        self.assertIsNone(hw.decode_spd(b""))

    def test_bandwidth(self):
        self.assertEqual(hw.bandwidth_mbs(8.0, 1), 984.6)
        self.assertEqual(hw.bandwidth_mbs(5.0, 4), 2000.0)
        self.assertEqual(hw.bandwidth_mbs(2.5, 1), 250.0)
        self.assertIsNone(hw.bandwidth_mbs(None, 4))
        self.assertIsNone(hw.link_speed("Unknown"))
        self.assertEqual(hw.link_speed("8.0 GT/s PCIe"), 8.0)
        self.assertIsNone(hw.link_width("255"))
        self.assertIsNone(hw.link_width("0"))

    def test_ethtool(self):
        text = ("Settings for enp16s0f1:\n\tSupported ports: [ TP ]\n"
                "\tSupported link modes:   100baseT/Full\n"
                "\t                        1000baseT/Full\n"
                "\t                        10000baseT/Full\n"
                "\tSupported pause frame use: Symmetric\n"
                "\tSpeed: 10000Mb/s\n\tSupports Wake-on: d\n\tWake-on: d\n")
        e = hw.parse_ethtool(text)
        self.assertEqual(e["max_mbps"], 10000)
        self.assertEqual(e["wol"], "d")

    def test_lspci(self):
        text = ("Slot:\t0000:10:00.0\nClass:\tEthernet controller [0200]\n"
                "Vendor:\tIntel Corporation [8086]\n"
                "Device:\tEthernet Controller X550 [1563]\nRev:\t01\n"
                "Driver:\tixgbe\nModule:\tixgbe\n\n")
        d = hw.parse_lspci(text)["0000:10:00.0"]
        self.assertEqual(d["device"], "Ethernet Controller X550")
        self.assertEqual(d["class_id"], "0200")
        self.assertEqual(d["modules"], ["ixgbe"])

    def test_sanitize(self):
        self.assertEqual(hw.sanitize("/sys/class/net/eth0/address", "aa:bb:cc:dd:ee:ff\n"),
                         "00:00:00:00:00:00\n")
        self.assertEqual(hw.sanitize("/sys/class/nvme/nvme0/serial", "S4EUNX0N\n"),
                         "REMOVED\n")
        out = hw.sanitize_output(["dmidecode"], "\tSerial Number: 1234\n\tUUID: abc\n")
        self.assertNotIn("1234", out)
        self.assertNotIn("abc", out)
        spd = hw.sanitize("/sys/bus/i2c/devices/0-0050/eeprom", bytes(range(256)) * 2)
        self.assertEqual(spd[325:329], b"\x00" * 4)

    def test_cpu_list(self):
        self.assertEqual(hw.cpu_list("0-3,8"), [0, 1, 2, 3, 8])
        self.assertEqual(hw.cpu_list(""), [])


class Fixtures(unittest.TestCase):

    def test_every_fixture_runs_clean(self):
        names = [os.path.basename(p)[:-5] for p in glob.glob(FIXTURES + "/*.json")]
        self.assertTrue(names)
        for name in names:
            with self.subTest(name):
                inv, lv, found = run(name)
                self.assertEqual(inv["errors"], [])
                self.assertTrue(inv["cpu"]["threads"])
                self.assertTrue(inv["memory"]["total_kb"])
                self.assertTrue(lv["cores"])
                self.assertIsInstance(found, list)
                # Nothing private in the inventory.
                blob = json.dumps(inv)
                self.assertNotRegex(blob, r"192\.168\.")
                self.assertNotRegex(blob, r"\b(?!00:00)([0-9a-f]{2}:){5}[0-9a-f]{2}\b")

    def test_qemu_arm64(self):
        inv, lv, found = run("qemu-arm64")
        self.assertEqual(inv["cpu"]["arch"], "aarch64")
        self.assertEqual(inv["system"]["virt"], "qemu")
        self.assertIn("virtual", codes(found))
        self.assertEqual(inv["graphics"], [])
        self.assertTrue(any(d["kind"] == "virtio" for d in inv["storage"]["disks"]))
        self.assertTrue(lv["interval"] > 0)

    def test_rk3588_board(self):
        # tools/synthetic-fixtures.py; from the CM3588 report in the forum.
        inv, lv, found = run("synthetic-rk3588")
        self.assertEqual(inv["cpu"]["model"],
                         "Rockchip RK3588 (4 x Cortex-A55 + 4 x Cortex-A76)")
        self.assertEqual(inv["system"]["boot"], "devicetree")
        self.assertTrue(inv["system"]["uboot"].startswith("2017.09"))
        kinds = {g["kind"]: g for g in inv["graphics"]}
        self.assertEqual(kinds["gpu"]["name"], "Mali-G610")
        self.assertTrue(kinds["display"]["display_only"])
        self.assertEqual(kinds["npu"]["driver"], "RKNPU")
        self.assertEqual(inv["memory"]["dt_bytes"], 8 << 30)
        self.assertEqual(lv["dmc_hz"], 528000000)

    def test_odroid_hc4_armhf(self):
        # A 32-bit kernel: core types from /proc/cpuinfo, not "ARMv8 Processor".
        inv, lv, found = run("synthetic-odroid-hc4-armhf")
        self.assertEqual(inv["cpu"]["model"],
                         "Amlogic S905X3/S905D3/S905Y3 (4 x Cortex-A55)")
        self.assertEqual(inv["system"]["boot"], "devicetree")
        self.assertEqual([g["name"] for g in inv["graphics"]], ["Mali-G31"])
        ddr = [s for s in lv["sensors"] if s["chip"] == "ddr_thermal"]
        self.assertEqual((ddr[0]["group"], ddr[0]["device"]), ("memory", None))

    def test_os_sources_first(self):
        # Where the OS names the SoC, the core types and the Mali model,
        # its names win over the tables (the tables are fallbacks). The
        # values differ from the tables on purpose, to show which won.
        with open(os.path.join(FIXTURES, "synthetic-odroid-hc4-armhf.json")) as f:
            data = json.load(f)
        files, dirs = data["files"], data["dirs"]
        dirs["/sys/bus/soc/devices"] = ["soc0", "soc1"]
        files["/sys/bus/soc/devices/soc0/family"] = ["jep106:0a41\n"]
        files["/sys/bus/soc/devices/soc0/soc_id"] = ["jep106:0a41:0001\n"]
        files["/sys/bus/soc/devices/soc1/family"] = ["Amlogic Meson\n"]
        files["/sys/bus/soc/devices/soc1/soc_id"] = ["SM1 (S905X3)\n"]
        data["cmds"]["journalctl -k -b -o cat --no-pager -g mali-[a-z]?[0-9]+ id 0x"] = [
            [0, "panfrost ffe40000.gpu: mali-g52 id 0x7402 major 0x0 minor 0x0 status 0x0\n"]]
        data["cmds"]["lscpu -J"] = [[0, json.dumps({"lscpu": [
            {"field": "Architecture:", "data": "aarch64"},
            {"field": "Vendor ID:", "data": "ARM", "children": [
                {"field": "Model name:", "data": "Cortex-A99"}]}]})]]
        inv = hw.inventory(hw.Replay(data), refresh=True, cache=False)
        self.assertEqual(inv["system"]["soc"], "Amlogic S905X3")
        self.assertEqual(inv["cpu"]["model"], "Amlogic S905X3 (4 x Cortex-A99)")
        self.assertEqual(inv["cpu"]["core_types"], [{"name": "Cortex-A99", "cpus": [0, 1, 2, 3]}])
        self.assertEqual(inv["cpu"]["core_names_from"], ["lscpu"])
        self.assertEqual([g["name"] for g in inv["graphics"]], ["Mali-G52"])

    def test_cm3588_recording(self):
        # A real FriendlyElec CM3588 NAS (forum, 8.0.3): vendor kernel 6.1,
        # no /sys/bus/soc, lscpu names both core types.
        inv, lv, found = run("friendlyelec-cm3588-rk3588")
        cpu = inv["cpu"]
        self.assertEqual(cpu["model"], "Rockchip RK3588 (4 x Cortex-A55 + 4 x Cortex-A76)")
        self.assertEqual(cpu["core_names_from"], ["lscpu"])
        # related_cpus is "0 1 2 3", not "0-3".
        self.assertEqual([p["cpus"] for p in cpu["policies"]], [[0, 1, 2, 3], [4, 5], [6, 7]])
        self.assertEqual([g["name"] for g in inv["graphics"] if g["kind"] == "gpu"], ["Mali-G610"])
        nvme = [d for d in inv["pci"] if d["class_id"] == "0108"][0]
        self.assertEqual((nvme["cur_width"], nvme["link_cap_width"]), (1, 4))
        self.assertIn("pcie_width", codes(found))

    def test_board_wires_fewer_lanes(self):
        # The CM3588 gives each M.2 slot one lane (num-lanes in the
        # controller's device tree node): no lane warning then.
        with open(os.path.join(FIXTURES, "friendlyelec-cm3588-rk3588.json")) as f:
            data = json.load(f)
        data["files"]["/sys/devices/platform/fe150000.pcie/of_node/num-lanes"] = [
            {"b64": "AAAAAQ=="}]
        inv = hw.inventory(hw.Replay(data), refresh=True, cache=False)
        nvme = [d for d in inv["pci"] if d["class_id"] == "0108"][0]
        self.assertEqual((nvme["link_cap_width"], nvme["board_lanes"]), (1, 1))
        self.assertEqual(nvme["max_width"], 4)
        lv = hw.live(hw.Replay(data), inv, cache=False)
        self.assertNotIn("pcie_width", codes(hw.findings(inv, lv)))

    def test_cpu_list(self):
        self.assertEqual(hw.cpu_list("0-3,8"), [0, 1, 2, 3, 8])
        self.assertEqual(hw.cpu_list("4 5\n"), [4, 5])
        self.assertEqual(hw.cpu_list(""), [])

    def test_geekom_ax7pro(self):
        # A real Ryzen 9 7940HS mini PC (forum, 8.0.5).
        inv, lv, found = run("geekom-ax7pro-ryzen9-7940hs")
        self.assertEqual([g["name"] for g in inv["graphics"]], ["Radeon 780M (Phoenix1)"])
        self.assertEqual(inv["cpu"]["dmi_max_mhz"], 5250)
        self.assertEqual([m["size_mb"] for m in inv["memory"]["modules"]], [16384, 16384])
        self.assertEqual(found, [])

    def test_gmktec_nucbox_g3(self):
        # A real Intel N100 mini PC on a Proxmox kernel (forum, 8.0.6).
        inv, lv, found = run("gmktec-nucbox-g3-n100")
        cpu = inv["cpu"]
        self.assertEqual((cpu["family"], cpu["model_id"], cpu["stepping"]), ("6", "190", "0"))
        self.assertIsNone(inv["system"]["chassis_type"])         # "<OUT OF SPEC>"
        self.assertEqual(inv["system"]["rtc"], ["rtc_cmos"])     # "rtc_cmos rtc_cmos"
        host = [d for d in inv["pci"] if d["addr"] == "0000:00:00.0"][0]
        self.assertIsNone(host["slot"])                          # firmware gives it "Slot 5"
        self.assertEqual(sorted(f["code"] for f in found),
                         ["gpu_awake", "nvme_slow_bridge", "nvme_slow_bridge"])
        # i915 gives only RC6 time: awake, not busy. The counter stayed
        # at 5358 ms over 122 hours (the iGPU is passed to Plex).
        gpu = lv["graphics"][0]
        self.assertNotIn("busy", gpu)
        self.assertEqual(gpu["awake"], 100.0)
        self.assertLess(gpu["asleep_since_boot"], 0.01)
        awake = [f for f in found if f["code"] == "gpu_awake"][0]
        self.assertEqual((awake["name"], round(awake["uptime_h"])), (inv["graphics"][0]["name"], 122))

    def test_gpu_awake_needs_a_day(self):
        inv, lv, found = run("gmktec-nucbox-g3-n100")
        lv["graphics"][0]["uptime_h"] = 3.0
        self.assertNotIn("gpu_awake", codes(hw.findings(inv, lv)))

    def test_hc4_recording(self):
        # A real Odroid HC4 on a mainline Armbian kernel (forum, 8.0.6):
        # the OS names the SoC, the cores and the Mali, no table needed.
        inv, lv, found = run("odroid-hc4-s905x3")
        self.assertEqual(inv["cpu"]["soc"], "Amlogic S905X3")
        self.assertEqual(hw.os_soc_name(fixture("odroid-hc4-s905x3")), "Amlogic S905X3")
        self.assertEqual(inv["cpu"]["core_names_from"], ["lscpu"])
        self.assertEqual(hw.kernel_log_mali(fixture("odroid-hc4-s905x3"), None), "Mali-G31")
        self.assertEqual([g["name"] for g in inv["graphics"] if g["kind"] == "gpu"], ["Mali-G31"])
        self.assertEqual(found, [])

    def test_cm3588_dt_lanes_recording(self):
        # The same CM3588 on 8.0.7: num-lanes is in the recording.
        inv, lv, found = run("friendlyelec-cm3588-rk3588-dt-lanes")
        nvme = [d for d in inv["pci"] if d["class_id"] == "0108"][0]
        self.assertEqual((nvme["board_lanes"], nvme["link_cap_width"], nvme["max_width"]), (1, 1, 4))
        self.assertEqual(found, [])

    def test_plugin_version(self):
        self.assertIsNone(hw.plugin_version(fixture("odroid-hc4-s905x3")))
        with open(os.path.join(FIXTURES, "odroid-hc4-s905x3.json")) as f:
            data = json.load(f)
        data["cmds"]["dpkg-query -W -f=${Version} openmediavault-hardwareinfo"] = [[0, "8.0.8"]]
        self.assertEqual(hw.plugin_version(hw.Replay(data)), "8.0.8")
        data["cmds"]["dpkg-query -W -f=${Version} openmediavault-hardwareinfo"] = [[0, "8.0.8; rm"]]
        self.assertIsNone(hw.plugin_version(hw.Replay(data)))

    def test_tables_when_os_is_silent(self):
        # lscpu names one type for two clusters: the table names both.
        inv, lv, found = run("synthetic-rk3588")
        self.assertEqual(inv["cpu"]["core_names_from"], ["table"])
        inv, lv, found = run("synthetic-odroid-hc4-armhf")
        self.assertEqual(inv["system"]["soc"], "Amlogic S905X3/S905D3/S905Y3")

    def test_firmware_max_speed_placeholder(self):
        # An i3-9100 board (forum report) gives "Max Speed: 8300 MHz";
        # the kernel's top clock is 3.6 GHz with turbo off.
        policies = [{"max_khz": 3600000}]
        self.assertIsNone(hw.plausible_max_mhz(8300, policies))
        self.assertEqual(hw.plausible_max_mhz(4200, policies), 4200)
        self.assertIsNone(hw.plausible_max_mhz(8300, []))
        self.assertEqual(hw.plausible_max_mhz(4100, []), 4100)
        inv, lv, found = run("ts877-ryzen7-2700")
        self.assertEqual(inv["cpu"]["dmi_max_mhz"], 4100)

    def test_soc_names(self):
        self.assertEqual(hw.soc_name(["raspberrypi,4-model-b", "brcm,bcm2711"]),
                         "Broadcom BCM2711")
        self.assertEqual(hw.soc_name(["radxa,rock-5b", "rockchip,rk3588"]),
                         "Rockchip RK3588")
        self.assertIsNone(hw.soc_name(["linux,dummy-virt"]))

    def test_ts877_ryzen(self):
        # An AMD desktop board: a 10 GbE card on one of its four lanes.
        inv, lv, found = run("ts877-ryzen7-2700")
        by = {f["code"]: f for f in found}
        self.assertEqual(by["pcie_width"]["width"], 1)
        self.assertEqual(by["pcie_width"]["cap_width"], 4)
        self.assertLess(by["nic_pcie"]["ceiling_mbps"], by["nic_pcie"]["max_mbps"])
        self.assertEqual(codes(found).count("pcie_width"), 1)
        self.assertEqual((by["memory_speed"]["speed"], by["memory_speed"]["rated"]), (1866, 2400))
        self.assertEqual(len(inv["memory"]["spd"]), 4)
        self.assertEqual(inv["memory"]["spd"][0]["speed"], 2400)
        # The NVIDIA card is a card, not integrated, and its sensors are
        # left to its own plugin; the QNAP chip is left to the QNAP plugin.
        self.assertEqual([g["integrated"] for g in inv["graphics"]], [False])
        chips = {x["chip"] for x in lv["sensors"]}
        self.assertNotIn("qnap8528", chips)
        self.assertNotIn("nvidia", chips)
        self.assertTrue(any(p["name"] == "package-0" for p in lv["power"]))

    def test_ts253d_celeron(self):
        # An Intel low-power board: two NVMe drives behind one PCIe switch.
        inv, lv, found = run("ts253d-celeron-j4125")
        by = {f["code"]: f for f in found}
        self.assertEqual(by["nvme_shared"]["drives"], 2)
        self.assertEqual(codes(found).count("nvme_slow_bridge"), 2)
        self.assertEqual((by["memory_speed"]["speed"], by["memory_speed"]["rated"]), (2400, 3200))
        gpu = inv["graphics"][0]
        self.assertTrue(gpu["integrated"])
        self.assertEqual(gpu["driver"], "i915")
        self.assertTrue(gpu.get("render"))
        self.assertTrue(lv["graphics"] and "act_mhz" in lv["graphics"][0])
        chips = {x["chip"] for x in lv["sensors"]}
        self.assertIn("coretemp", chips)
        self.assertFalse(chips & {"qnap8528", "qm2"})
        self.assertIn("dram", [p["name"] for p in lv["power"]])


if __name__ == "__main__":
    unittest.main()
