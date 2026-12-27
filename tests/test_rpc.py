"""Runs the PHP RPC service against every fixture, in a php:8.4-cli
container (Debian 13 ships PHP 8.4). Skipped when Docker is missing, so
`make test` works on a build host without it; `make test-php` requires it.
"""

import glob
import json
import os
import shutil
import subprocess
import tempfile
import unittest

from test_hardwareinfo import FIXTURES, ROOT, hw, run

IMAGE = os.environ.get("PHP_IMAGE", "php:8.4-cli")
REQUIRE = os.environ.get("REQUIRE_PHP") == "1"


def docker_ok():
    if shutil.which("docker") is None:
        return False
    return subprocess.run(["docker", "info"], stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL).returncode == 0


RECORDING = "H4sIAAAAAAAC/6tWSsvMSS1WslKorq0FAHWDSiENAAAA"


def rpc(name, change=None):
    inv, lv, found = run(name)
    data = {"version": 1, "inventory": inv, "live": lv, "findings": found}
    if change:
        change(data)
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "current.json"), "w") as f:
            json.dump(data, f)
        # The stub helper: `record` gives a tiny recording, `get` the data.
        script = ("printf '#!/bin/sh\\n[ \"$1\" = record ] && { echo %s; exit 0; }\\n"
                  "cat /data/current.json\\n' > /usr/sbin/hardwareinfo" % RECORDING +
                  " && chmod 755 /usr/sbin/hardwareinfo"
                  " && php -d display_errors=stderr /src/tests/php/harness.php")
        proc = subprocess.run(
            ["docker", "run", "--rm", "-v", ROOT + ":/src:ro", "-v", tmp + ":/data:ro",
             IMAGE, "sh", "-c", script],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=300)
    if proc.returncode != 0:
        raise AssertionError(proc.stderr.decode() + proc.stdout.decode()[-2000:])
    return json.loads(proc.stdout.decode())


def cells(rows):
    for row in rows:
        for value in row.values():
            if isinstance(value, dict):
                yield value


@unittest.skipUnless(REQUIRE or docker_ok(), "Docker is not available")
class Rpc(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.results = {}
        for path in sorted(glob.glob(FIXTURES + "/*.json")):
            name = os.path.basename(path)[:-5]
            cls.results[name] = rpc(name)

    def test_every_method_answers(self):
        for name, out in self.results.items():
            with self.subTest(name):
                self.assertTrue(out["role_checked"])
                plain = out["plain"]
                for method, rows in plain.items():
                    if method in ("getGauges", "getSettings", "getReport", "getRecording"):
                        continue
                    self.assertIsInstance(rows, list, method)
                for cell in cells([r for m in plain.values() if isinstance(m, list) for r in m]):
                    self.assertIn(cell["type"], ("text", "progressBar"))
                    if cell["type"] == "progressBar":
                        self.assertTrue(0 <= cell["value"] <= 100)
                self.assertTrue(plain["getOverview"])
                self.assertTrue(plain["getFindings"])
                self.assertIn("Hardware report", plain["getReport"])

    def test_recording_download(self):
        # OMV's download proxy sends "content" as the file.
        rec = self.results["qemu-arm64"]["plain"]["getRecording"]
        self.assertEqual(rec["filename"], "hardwareinfo-record.txt")
        self.assertEqual(rec["content"], RECORDING + "\n")
        self.assertEqual(rec["headers"]["Content-Type"], "text/plain")
        # OMV refuses a method on download.php (HTTP 403) unless it is
        # registered for that entry point.
        options = self.results["qemu-arm64"]["method_options"]
        self.assertEqual(options["getRecording"], {"allowlist": ["download"]})
        self.assertEqual(options["getReport"], [])

    def test_throttle_counts_singular(self):
        def heat(data):
            data["live"]["throttle"] = {"core": 1, "package": 3}
            data["findings"].append({"code": "throttle", "level": "info",
                                     "core": 1, "package": 3})
        out = json.dumps(rpc("ts877-ryzen7-2700", heat)["plain"])
        self.assertIn("1 time on cores, 3 times on the package, since boot", out)
        self.assertIn("1 time on cores and 3 times on the package since boot", out)
        self.assertNotIn("1 times", out)

    def test_forum_recordings(self):
        cm = self.results["friendlyelec-cm3588-rk3588"]["plain"]["getReport"]
        # 7.98 GiB from the boot loader prints as 8 GiB: no note.
        self.assertIn("Installed | 8 GiB\n", cm)
        self.assertNotIn("CPUs : Range", cm)
        self.assertIn("CPUs 4-5: Range", cm)
        hc4 = self.results["synthetic-odroid-hc4-armhf"]["plain"]["getReport"]
        self.assertIn("the boot loader reports", hc4)
        ax7 = self.results["geekom-ax7pro-ryzen9-7940hs"]["plain"]["getReport"]
        self.assertIn("Integrated graphics | Radeon 780M (Phoenix1)", ax7)
        self.assertNotIn("AMD AMD", ax7)
        self.assertNotIn("Advanced Micro Devices Phoenix1", ax7)

    def test_gmktec_wording(self):
        g3 = self.results["gmktec-nucbox-g3-n100"]["plain"]["getReport"]
        self.assertIn("(1 channel x 3200 MT/s x 8 bytes)", g3)
        self.assertIn("Family, model, stepping | 6, 190, 0", g3)
        self.assertIn("| 6.0 Gb/s", g3)
        self.assertNotIn("Gbps", g3)
        self.assertIn("Board | GMKtec\n", g3)
        self.assertNotIn("OUT OF SPEC", g3)
        self.assertIn("CP1500 AVR UPS | Keyboard, mouse, UPS or other HID device", g3)

    def test_intel_gpu_awake(self):
        g3 = self.results["gmktec-nucbox-g3-n100"]["plain"]
        report = g3["getReport"]
        self.assertIn("| Awake (not in RC6 sleep) | 100 % of the time.", report)
        self.assertIn("| Asleep since boot | 0.001 % of 122 hours", report)
        self.assertNotIn("| Busy |", report)
        self.assertIn("almost never sleeps", report)
        self.assertEqual(g3["getGauges"]["gpu_busy"], 100.0)

    def test_real_hc4(self):
        hc4 = self.results["odroid-hc4-s905x3"]["plain"]["getReport"]
        self.assertIn("Model | Hardkernel ODROID-HC4\n", hc4)
        self.assertIn("Integrated graphics | Mali-G31\n", hc4)
        self.assertIn("System on chip | Amlogic S905X3\n", hc4)
        self.assertIn("OK | No problems found.", hc4)
        cm = self.results["friendlyelec-cm3588-rk3588-dt-lanes"]["plain"]["getReport"]
        self.assertIn("The board wires 1 lane to this slot", cm)

    def test_plugin_version_row(self):
        def version(data):
            data["inventory"]["plugin_version"] = "8.0.8"
        out = rpc("odroid-hc4-s905x3", version)["plain"]["getReport"]
        self.assertIn("-- This plugin\n", out)
        self.assertIn("  Version | 8.0.8\n", out)
        self.assertNotIn("  Version |", self.results["odroid-hc4-s905x3"]["plain"]["getReport"])

    def test_board_lanes_note(self):
        def wired(data):
            for d in data["inventory"]["pci"]:
                if d["class_id"] == "0108":
                    d["board_lanes"] = d["link_cap_width"] = 1
            data["findings"] = [f for f in data["findings"] if f["code"] != "pcie_width"]
        out = json.dumps(rpc("friendlyelec-cm3588-rk3588", wired)["plain"]["getPcie"])
        self.assertIn("The board wires 1 lane to this slot", out)
        self.assertNotIn("Uses 1 of 4 lanes", out)

    def test_report_has_no_private_data(self):
        for name, out in self.results.items():
            for variant in ("plain", "serials"):
                report = out[variant]["getReport"]
                self.assertNotRegex(report, r"\b([0-9a-f]{2}:){5}[0-9a-f]{2}\b")
                # PCI class and device names such as "Serial bus controller"
                # and "Serial ATA Controller" are fine.
                self.assertNotIn("serial ", report.lower().replace("serial port", "")
                                 .replace("serial bus", "").replace("serial ata", ""))

    def test_qemu(self):
        out = self.results["qemu-arm64"]["plain"]
        texts = json.dumps(out["getFindings"])
        self.assertIn("virtual machine", texts)
        sensors = out["getSensors"]
        self.assertIn("virtual machine has no sensors", json.dumps(sensors))

    def test_arm_boards(self):
        rk = self.results["synthetic-rk3588"]["plain"]
        overview = json.dumps(rk["getOverview"])
        self.assertIn("Rockchip RK3588 (4 x Cortex-A55 + 4 x Cortex-A76)", overview)
        self.assertNotIn("Legacy BIOS", overview)
        self.assertIn("U-Boot 2017.09", overview)
        self.assertNotIn("OVMF", overview)
        self.assertIn("Mali-G610", overview)
        self.assertNotIn("display-subsystem", overview)
        self.assertIn("AI accelerator", overview)
        self.assertIn("8 GiB on the board", overview)
        hc4 = self.results["synthetic-odroid-hc4-armhf"]["plain"]
        overview = json.dumps(hc4["getOverview"])
        self.assertIn("U-Boot 2024.04-armbian-2024.04-S2504, device tree", overview)
        self.assertNotIn("ARMv8 Processor", overview)
        modules = hc4["getMemoryModules"]
        self.assertEqual(len(modules), 1)
        self.assertIn("Soldered", modules[0]["slot"])
        self.assertIn("Memory temperature (ddr_thermal)", json.dumps(hc4["getMemoryLive"]))
        self.assertIn("4 GiB on the board", overview)
        self.assertIn("Mali-G31", overview)
        self.assertEqual(modules[0]["size"], "4 GiB")
        memory = json.dumps(hc4["getMemory"])
        self.assertIn("4 GiB (the boot loader reports 3.8 GiB", memory)
        usb = json.dumps(hc4["getUsb"])
        self.assertIn("root hub, 1 port\"", usb)
        system = {(r["group"], r["property"]): r["value"]["value"] for r in hc4["getSystem"]}
        self.assertEqual(system[("Firmware", "Boot mode")],
                         "Boot loader with device tree (no BIOS or UEFI)")
        self.assertEqual(system[("Firmware", "Boot loader")], "U-Boot 2024.04-armbian-2024.04-S2504")


if __name__ == "__main__":
    unittest.main()
