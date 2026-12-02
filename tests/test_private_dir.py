# SPDX-License-Identifier: GPL-2.0-only
"""T2_PRIVATE_DIR is required and has no home-directory default."""

import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))

from t2_private_dir import operator_private_root  # noqa: E402


PROBES = (
    "bridge-aks-bind-c4.py",
    "bridge-aks-create-c1.py",
    "bridge-aks-export-c3.py",
    "bridge-xpc-authorized-enroll.py",
    "bridge-xpc-delete-d1.py",
    "bridge-xpc-enroll-c5.py",
    "bridge-xpc-enroll-e1.py",
    "bridge-xpc-enroll-e4.py",
    "bridge-xpc-match-f1-authorized.py",
    "bridge-xpc-match-targeted.py",
    "bridge-xpc-match74-authorized.py",
    "bridge-xpc-match74-probe.py",
    "bridge-xpc-match74-session.py",
)


class OperatorPrivateRootTests(unittest.TestCase):
    def test_unset_names_the_variable_without_a_home_path(self):
        env = os.environ.copy()
        env.pop("T2_PRIVATE_DIR", None)
        with patch.dict(os.environ, env, clear=True):
            with self.assertRaises(ValueError) as caught:
                operator_private_root()
        message = str(caught.exception)
        self.assertIn("T2_PRIVATE_DIR", message)
        self.assertNotIn("/" + "home" + "/", message)
        self.assertNotIn("/" + "Users" + "/", message)

    def test_empty_is_rejected(self):
        with patch.dict(os.environ, {"T2_PRIVATE_DIR": "   "}):
            with self.assertRaises(ValueError):
                operator_private_root()

    def test_set_path_resolves(self):
        with tempfile.TemporaryDirectory() as tmp:
            with patch.dict(os.environ, {"T2_PRIVATE_DIR": tmp}):
                self.assertEqual(operator_private_root(), Path(tmp).resolve())

    def test_listed_probes_read_the_helper(self):
        for name in PROBES:
            text = (ROOT / "experiments" / "mba91" / name).read_text(encoding="utf-8")
            self.assertIn("operator_private_root", text)
            self.assertNotIn("PRIVATE_ROOT", text)
            self.assertNotRegex(text, r"/home/[A-Za-z0-9]")
            self.assertNotRegex(text, r"/Users/[A-Za-z0-9]")


if __name__ == "__main__":
    unittest.main()
