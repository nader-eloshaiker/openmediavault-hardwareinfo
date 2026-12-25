"""The apt repository files: the source the package ships, its key, the
pin, the install script and the Pages workflow that signs the repository
must all agree, or Update Management silently stops offering updates."""

import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SITE = "https://nader-eloshaiker.github.io/openmediavault-hardwareinfo/"


def read(*parts):
    with open(os.path.join(ROOT, *parts)) as f:
        return f.read()


class AptRepository(unittest.TestCase):

    def test_source_points_at_the_site_and_the_shipped_key(self):
        src = read("etc", "apt", "sources.list.d", "omv-hardwareinfo.sources")
        self.assertIn("URIs: " + SITE + "apt/\n", src)
        key = re.search(r"^Signed-By: (\S+)$", src, re.M).group(1)
        self.assertEqual(key, "/usr/share/keyrings/omv-hardwareinfo.asc")
        self.assertIn("BEGIN PGP PUBLIC KEY BLOCK", read(key.lstrip("/")))
        self.assertNotIn("PRIVATE", read(key.lstrip("/")))

    def test_pin_allows_only_the_plugin(self):
        pin = read("etc", "apt", "preferences.d", "omv-hardwareinfo.pref")
        pages = read(".github", "workflows", "pages.yml")
        origin = re.search(r"Release::Origin=(\S+)", pages).group(1)
        self.assertEqual(pin.count("Pin: release o=%s\n" % origin), 2)
        self.assertIn("Package: openmediavault-hardwareinfo\n", pin)
        self.assertRegex(pin, r"Package: \*\nPin: release o=\S+\nPin-Priority: -1")

    def test_install_script_uses_the_same_paths(self):
        script = read("docs", "install")
        self.assertIn('SITE="%s"' % SITE.rstrip("/"), script)
        for path in ("/etc/apt/sources.list.d/omv-hardwareinfo.sources",
                     "/etc/apt/preferences.d/omv-hardwareinfo.pref",
                     "/usr/share/keyrings/omv-hardwareinfo.asc"):
            self.assertIn(path, script)
            self.assertTrue(os.path.exists(os.path.join(ROOT, path.lstrip("/"))), path)

    def test_package_installs_etc(self):
        self.assertIn("etc/* etc", read("debian", "install").splitlines())


if __name__ == "__main__":
    unittest.main()
