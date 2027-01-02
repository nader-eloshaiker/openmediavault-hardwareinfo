"""Checks on the workbench YAML files that need no browser."""

import glob
import os
import re
import subprocess
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WB = os.path.join(ROOT, "usr", "share", "openmediavault", "workbench")
RPC = os.path.join(ROOT, "usr", "share", "openmediavault", "engined", "rpc",
                   "hardwareinfo.inc")
# Cell templates that escape their value. `html` and `template` do not.
SAFE = {"text", "chip", "shapeShifter", "progressBar"}


def files(sub="**"):
    return sorted(glob.glob(os.path.join(WB, sub, "*.yaml"), recursive=True))


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def columns(text):
    """(prop, cellTemplateName or None) of every column, by indentation."""
    found = []
    lines = text.split("\n")
    for i, line in enumerate(lines):
        m = re.match(r"^(\s*)- name: ", line)
        if not m:
            continue
        indent = len(m.group(1))
        prop, tpl = None, None
        for nxt in lines[i + 1:]:
            if not nxt.strip():
                continue
            if len(nxt) - len(nxt.lstrip()) <= indent:
                break
            p = re.match(r"^\s*prop:\s*(\S+)", nxt)
            t = re.match(r"^\s*cellTemplateName:\s*(\S+)", nxt)
            if p:
                prop = p.group(1)
            if t:
                tpl = t.group(1)
        if prop:
            found.append((prop, tpl))
    return found


class Workbench(unittest.TestCase):

    def test_generated_files_are_current(self):
        before = {p: read(p) for p in files()}
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "gen-workbench.py")],
                       check=True, stdout=subprocess.DEVNULL)
        after = {p: read(p) for p in files()}
        self.assertEqual(before, after, "run tools/gen-workbench.py and commit")

    def test_every_column_escapes(self):
        total = 0
        for path in files():
            for prop, tpl in columns(read(path)):
                total += 1
                where = "%s: %s" % (os.path.relpath(path, ROOT), prop)
                self.assertIn(tpl, SAFE, where)
        self.assertGreater(total, 40)

    def test_ui_text_has_no_html_characters(self):
        # The text cells escape once more, so "System > QNAP" would show
        # as "System &gt; QNAP". Use the UI's own separator "›" instead.
        with open(RPC) as f:
            texts = re.findall(r'gettext\("((?:[^"\\]|\\.)*)"\)', f.read())
        self.assertTrue(texts)
        for text in texts:
            self.assertNotRegex(text, r"[<>&]", text)

    def test_no_escaped_quotes(self):
        for path in files():
            self.assertNotIn('\\"', read(path), path)

    def test_routes_and_components(self):
        components = set()
        for path in files("component.d"):
            m = re.search(r"^  name: (\S+)$", read(path), re.M)
            components.add(m.group(1))
            self.assertEqual(os.path.basename(path), m.group(1) + ".yaml")
        urls = set()
        for path in files("route.d"):
            text = read(path)
            urls.add(re.search(r'url: "([^"]+)"', text).group(1))
            self.assertIn(re.search(r"component: (\S+)", text).group(1), components, path)
        for path in files("navigation.d"):
            self.assertIn(re.search(r'url: "([^"]+)"', read(path)).group(1), urls, path)

    def test_forms_can_be_saved(self):
        for path in files("component.d"):
            text = read(path)
            if "type: formPage" in text and "post:" in text:
                self.assertIn("template: submit", text, path)

    def test_state_and_widget_ids_unique(self):
        ids = []
        for path in files():
            ids += re.findall(r"(?:stateId|  id): ([0-9a-f-]{36})", read(path))
        self.assertEqual(len(ids), len(set(ids)))

    def test_dashboard_widgets(self):
        """OMV 8.10 format: each widget names its data once, in dataSource;
        the ids users have chosen never change; live charts poll at most
        every 5 s with 1 to 4 series; the package needs OMV 8.10."""
        kept = {"c4f1a8e2-7d3b-4e96-a05c-2b9e6d1f8a37", "e7b2c591-4a6f-4d08-9e3b-8c1d5f2a7e60",
                "2a9d7f3c-1e5b-4c80-b6d4-9f0e3a7c2b58", "5f3b8d21-6c4a-4e97-8b0d-1a7e9c2f5d36",
                "8b6e4a19-3d7c-4f25-a9e1-6c0b2d8f4e73", "0d9c2e57-8a1f-4b63-9e4d-3b7f6a2c1e08"}
        ids = set()
        for path in files("dashboard.d"):
            text = read(path)
            ids.add(re.search(r"^  id: (\S+)$", text, re.M).group(1))
            self.assertEqual(len(re.findall(r"^  dataSource:$", text, re.M)), 1, path)
            self.assertNotRegex(text, r"^\s+(request|store):$", path)
            if "type: livechart" in text:
                self.assertGreaterEqual(int(re.search(r"reloadPeriod: (\d+)", text).group(1)), 5000)
                self.assertIn(len(re.findall(r"^      - prop: ", text, re.M)), range(1, 5), path)
        self.assertLessEqual(kept, ids)
        with open(os.path.join(ROOT, "debian", "control"), encoding="utf-8") as f:
            self.assertIn("openmediavault (>= 8.10.0)", f.read())

    def test_methods_exist(self):
        rpc = read(RPC)
        registered = set(re.findall(r'registerMethod\("(\w+)"\)', rpc))
        for name in registered:
            self.assertRegex(rpc, r"public function %s\(\$params, \$context\)" % name)
            body = rpc.split("public function %s(" % name, 1)[1].split("\n\t}\n", 1)[0]
            self.assertIn("OMV_ROLE_ADMINISTRATOR", body, name)
        for path in files():
            for method in re.findall(r"method: (\w+)", read(path)):
                self.assertIn(method, registered, path)


if __name__ == "__main__":
    unittest.main()
