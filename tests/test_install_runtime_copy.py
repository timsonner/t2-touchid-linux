# SPDX-License-Identifier: GPL-2.0-only
"""install.sh copies runtime Python and leaves research probes in the tree."""

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]

PROBES = (
    "bridge-aks-bind-c4.py",
    "bridge-aks-create-c1.py",
    "bridge-aks-export-c3.py",
    "bridge-aks-native-501.py",
    "bridge-aks-verify-c4b.py",
    "bridge-xpc-authorized-enroll.py",
    "bridge-xpc-delete-d1.py",
    "bridge-xpc-enroll-c5.py",
    "bridge-xpc-enroll-e1.py",
    "bridge-xpc-enroll-e4.py",
    "bridge-xpc-enroll-native-501.py",
    "bridge-xpc-enroll-u1.py",
    "bridge-xpc-match-f1-authorized.py",
    "bridge-xpc-match-targeted.py",
    "bridge-xpc-match74-authorized.py",
    "bridge-xpc-match74-probe.py",
    "bridge-xpc-match74-session.py",
    "bridge-xpc-session-selftest.py",
)


class InstallRuntimeCopyTests(unittest.TestCase):
    def test_installer_copies_runtime_python_only(self):
        text = (ROOT / "install.sh").read_text(encoding="utf-8")
        self.assertNotIn('"$source_dir/src/"*.py', text)
        self.assertIn('"$source_dir/src/"t2-*.py', text)
        self.assertIn('"$source_dir/src/"t2_*.py', text)
        self.assertIn('"$source_dir/src/discover-biometric-port.py"', text)
        self.assertIn('"$source_dir/src/bridge-xpc-probe.py"', text)
        for name in PROBES:
            self.assertNotIn(name, text)
            self.assertFalse((ROOT / "src" / name).exists(), name)
            self.assertTrue((ROOT / "experiments" / "mba91" / name).is_file(), name)


if __name__ == "__main__":
    unittest.main()
