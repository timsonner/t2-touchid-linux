#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only

import subprocess
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class ShellPackagingTests(unittest.TestCase):
    def test_pam_install_and_migration(self):
        self._run("tests/test_pam_install.sh")

    def test_kernel_rebuild_hook(self):
        self._run("tests/test_rebuild_modules.sh")

    def _run(self, relative):
        completed = subprocess.run(
            ["bash", str(ROOT / relative)],
            check=False,
            text=True,
            capture_output=True,
        )
        self.assertEqual(
            completed.returncode,
            0,
            completed.stdout + "\n" + completed.stderr,
        )


if __name__ == "__main__":
    unittest.main()
