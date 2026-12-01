# SPDX-License-Identifier: GPL-2.0-only
"""Matcher tests for the public-tree privacy scan."""

import sys
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import privacy_scan  # noqa: E402


class PrivacyCheckTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rules = privacy_scan.load_rules(ROOT)

    def test_raw_uuid_and_home_path_fail(self):
        sample_uuid = "11111111-2222-3333-4444-555555555555"
        home = "/" + "home" + "/" + "alice" + "/Private"
        users = "/" + "Users" + "/" + "alice" + "/foo"
        uuid_findings = privacy_scan.scan_text(
            "notes.md", sample_uuid + "\n", self.rules
        )
        home_findings = privacy_scan.scan_text(
            "notes.md", home + "\n" + users + "\n", self.rules
        )
        self.assertIn("canonical-uuid", {item.kind for item in uuid_findings})
        self.assertEqual(
            [item.kind for item in home_findings], ["home-path", "home-path"]
        )

    def test_placeholder_and_shell_user_pass(self):
        text = (
            "dir <HW_UUID> boot <BOOT_UUID> id <IDENTITY_UUID>\n"
            "bridge <BRIDGE_BOOT_UUID> sha <ARCHIVE_SHA256>\n"
            'dscl . -read "/Users/$username" NFSHomeDirectory\n'
        )
        self.assertEqual(
            privacy_scan.scan_text("notes.md", text, self.rules), []
        )

    def test_uuid_prefix_fails_until_allowlisted(self):
        dotted = "abcdef12" + "-" + "..."
        ellipsis = "abcdef12" + "-\u2026"
        for sample in (dotted, ellipsis):
            findings = privacy_scan.scan_text(
                "notes.md", "boot " + sample + "\n", self.rules
            )
            self.assertIn("uuid-prefix", {item.kind for item in findings})
        allowed = privacy_scan.scan_text(
            "docs/FINDINGS.md",
            "SOURCE_VERSION " + dotted + "\n",
            self.rules,
        )
        self.assertEqual(allowed, [])

    def test_context_window_is_limited_to_named_files(self):
        sample_uuid = "11111111-2222-3333-4444-555555555555"
        split = "image UUID\n" + sample_uuid + "\n"
        self.assertEqual(
            privacy_scan.scan_text("docs/FINDINGS.md", split, self.rules),
            [],
        )
        outside = privacy_scan.scan_text("notes.md", split, self.rules)
        self.assertIn("canonical-uuid", {item.kind for item in outside})
        same_line = privacy_scan.scan_text(
            "notes.md", "image UUID " + sample_uuid + "\n", self.rules
        )
        self.assertEqual(same_line, [])

    def test_tests_directory_uuids_are_allowlisted(self):
        sample_uuid = "11111111-2222-3333-4444-555555555555"
        self.assertEqual(
            privacy_scan.scan_text(
                "tests/example.py", sample_uuid + "\n", self.rules
            ),
            [],
        )

    def test_sentinel_and_absent_uuid_pass(self):
        text = (ROOT / "src" / "t2_bridge_wire.py").read_text(encoding="utf-8")
        self.assertEqual(
            privacy_scan.scan_text(
                "src/t2_bridge_wire.py", text, self.rules
            ),
            [],
        )
        absent = "00000000-0000-0000-0000-000000000000"
        self.assertEqual(
            privacy_scan.scan_text(
                "src/t2_baseline.py", 'uuid == "' + absent + '"\n', self.rules
            ),
            [],
        )

    def test_configured_hostnames_fail(self):
        self.assertGreaterEqual(len(self.rules.hostnames), 3)
        for name in self.rules.hostnames:
            findings = privacy_scan.scan_text(
                "notes.md", "host " + name + "\n", self.rules
            )
            self.assertIn("hostname", {item.kind for item in findings})

    def test_repository_tree_is_clean(self):
        self.assertEqual(
            privacy_scan.scan_repository(ROOT, self.rules), []
        )


if __name__ == "__main__":
    unittest.main()
