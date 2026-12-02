# SPDX-License-Identifier: GPL-2.0-only
"""Research module parameters default off; MBA91 opts in with one profile."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT / "src/t2_sep_transport.c"
INSTALLER = ROOT / "install.sh"
LOADER = ROOT / "src/t2-sep-transport-load.sh"
WARM = ROOT / "experiments/mba91/warm-bringup-mba91.sh"

MBA91_PROFILE = (
    "register_ool=1 register_acm=1 aks_msi=1 aks_ool_dma32=1 "
    "aks_acm_canary=1 aks_lab=1 aks_cap_trace=1 aks_start_cpu=0 "
    "aks_ep0_nop=0 aks_discover=0 aks_device_state_canary=0"
)

RESEARCH_PARAMETERS = {
    "aks_cap_zero_time",
    "aks_cap_trace",
    "aks_cap_accept_any_ep7",
    "aks_cap_timeout_sec",
    "aks_cap_variant",
    "aks_ool_dma32",
    "aks_msi",
    "aks_start_cpu",
    "aks_ep0_nop",
    "aks_discover",
    "aks_discover_ms",
    "aks_acm_canary",
    "aks_device_state_canary",
    "aks_lab",
}

UPSTREAM_PARAMETERS = {
    "register_ool",
    "probe_capabilities",
    "register_acm",
    "aks_platform_asid",
    "aks_platform_proc_uniqueid",
    "aks_platform_cdhash",
}

MODULE_PARAM = re.compile(
    r"module_param(?:_string)?\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*,"
)
DECLARATION = re.compile(
    r"^static\s+(bool|uint|ulong|char)\s+([A-Za-z_][A-Za-z0-9_]*)"
    r"(?:\[[^\]]*\])?(?:\s*=\s*([^;]+))?;",
    re.MULTILINE,
)
ASSIGNMENT = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)=([0-9]+)\b")
BASH_WORD = re.compile(r"\b(if|fi|else|elif)\b")


def split_bash_if(text: str, header: str) -> tuple[str, str]:
    start = text.index(header)
    pos = start + len(header)
    depth = 1
    then_end = None
    else_at = None
    for match in BASH_WORD.finditer(text, pos):
        word = match.group(1)
        if word == "if":
            depth += 1
        elif word == "fi":
            depth -= 1
            if depth == 0:
                if else_at is None:
                    return text[pos:match.start()], ""
                return text[pos:then_end], text[else_at:match.start()]
        elif word in {"else", "elif"} and depth == 1 and else_at is None:
            then_end = match.start()
            else_at = match.end()
    raise AssertionError(f"unclosed conditional: {header}")


def join_continuations(text: str) -> str:
    return re.sub(r"\\\n\s*", " ", text)


def assignments(text: str) -> dict[str, str]:
    return dict(ASSIGNMENT.findall(join_continuations(text)))


def insmod_command(text: str) -> str:
    lines = text.splitlines()
    for index, line in enumerate(lines):
        if not re.match(r"\s*insmod\s", line):
            continue
        chunk = [line]
        while chunk[-1].rstrip().endswith("\\"):
            index += 1
            chunk.append(lines[index])
        return join_continuations("\n".join(chunk))
    raise AssertionError("insmod command not found")


def parse_initializer(kind: str, raw: str | None):
    if raw is None or not raw.strip():
        if kind == "bool":
            return False
        if kind == "char":
            return ""
        return 0
    text = raw.strip()
    if kind == "bool":
        if text == "true":
            return True
        if text == "false":
            return False
        raise AssertionError(f"unparsed bool initializer {text}")
    if kind in {"uint", "ulong"}:
        return int(text, 0)
    return text


def module_parameters(source: str) -> dict[str, tuple[str, object]]:
    declarations = {
        match.group(2): (match.group(1), match.group(3))
        for match in DECLARATION.finditer(source)
    }
    found: dict[str, tuple[str, object]] = {}
    for name in MODULE_PARAM.findall(source):
        if name not in declarations:
            raise AssertionError(f"{name}: missing static declaration")
        kind, raw = declarations[name]
        found[name] = (kind, parse_initializer(kind, raw))
    return found


class ModuleParameterDefaultTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = MODULE.read_text(encoding="utf-8")
        cls.params = module_parameters(cls.source)
        cls.installer = INSTALLER.read_text(encoding="utf-8")
        cls.loader = LOADER.read_text(encoding="utf-8")
        cls.warm = WARM.read_text(encoding="utf-8")
        header = "if [[ $mba91_warm_sep == 1 ]]; then"
        cls.install_then, cls.install_else = split_bash_if(cls.installer, header)
        cls.loader_then, cls.loader_else = split_bash_if(cls.loader, header)

    def test_bool_defaults_are_off_and_only_discover_window_is_nonzero(self):
        nonzero = []
        for name, (kind, value) in self.params.items():
            if kind == "bool":
                self.assertFalse(value, name)
            elif kind in {"uint", "ulong"} and value != 0:
                nonzero.append(name)
        self.assertEqual(self.params["aks_cap_timeout_sec"], ("uint", 0))
        self.assertEqual(self.params["aks_cap_variant"], ("uint", 0))
        self.assertEqual(nonzero, ["aks_discover_ms"])
        self.assertNotIn("research default: true", self.source)
        self.assertNotIn("research default: 30", self.source)

    def test_unknown_parameter_must_be_allowlisted_default_off(self):
        allowed = RESEARCH_PARAMETERS | UPSTREAM_PARAMETERS
        for name in self.params:
            if name not in allowed:
                self.fail(f"{name}: add it to the allowlist with default off")
        self.assertEqual(len(RESEARCH_PARAMETERS), 14)
        for name in allowed:
            self.assertIn(name, self.params, name)

    def test_upstream_shared_parameters_keep_upstream_defaults(self):
        self.assertEqual(self.params["register_ool"], ("bool", False))
        self.assertEqual(self.params["probe_capabilities"], ("bool", False))
        self.assertEqual(self.params["register_acm"], ("bool", False))
        self.assertEqual(self.params["aks_platform_asid"], ("uint", 0))
        self.assertEqual(self.params["aks_platform_proc_uniqueid"], ("ulong", 0))
        self.assertEqual(self.params["aks_platform_cdhash"], ("char", ""))

    def test_non_mba_installer_is_observation_only(self):
        self.assertNotIn("options t2_sep_transport", self.install_else)
        self.assertIn("observation-only by default", self.install_else)
        self.assertIn(
            "module_options='# observation-only by default; "
            "t2-sep-transport-load passes register_ool=1 explicitly'",
            self.install_else,
        )
        self.assertIn(MBA91_PROFILE, self.install_then)

    def test_profile_agrees_across_installer_loader_and_warm_script(self):
        install_set = assignments(self.install_then)
        loader_set = assignments(self.loader_then)
        warm_set = assignments(insmod_command(self.warm))
        self.assertEqual(install_set, loader_set)
        self.assertEqual(install_set, warm_set)
        self.assertEqual(install_set, assignments(MBA91_PROFILE))
        self.assertNotIn("probe_capabilities", install_set)
        self.assertNotIn("probe_capabilities", loader_set)
        self.assertNotIn("probe_capabilities", warm_set)

    def test_effective_mba91_values_match_the_pre_change_executing_set(self):
        frozen = {
            "register_ool": 1,
            "register_acm": 1,
            "aks_msi": 1,
            "aks_ool_dma32": 1,
            "aks_acm_canary": 1,
            "aks_lab": 1,
            "aks_cap_trace": 1,
            "aks_start_cpu": 0,
            "aks_ep0_nop": 0,
            "aks_discover": 0,
            "aks_device_state_canary": 0,
            "probe_capabilities": 0,
        }
        effective = {}
        for name, (kind, value) in self.params.items():
            if kind == "bool":
                effective[name] = 1 if value else 0
            elif kind in {"uint", "ulong"}:
                effective[name] = int(value)
        for name, raw in assignments(self.install_then).items():
            effective[name] = int(raw)
        for name, expected in frozen.items():
            self.assertEqual(effective[name], expected, name)

    def test_loader_non_mba_line_passes_no_research_parameters(self):
        expected = '/usr/bin/modprobe "$module" register_ool=1 probe_capabilities=1'
        stripped = [
            line.strip()
            for line in self.loader_else.splitlines()
            if line.strip() and not line.strip().startswith("#")
        ]
        self.assertIn(expected, stripped)
        outside = self.loader.replace(self.loader_then, "", 1)
        self.assertIsNone(
            re.search(r"\baks_[A-Za-z0-9_]+=", outside),
            "aks_* parameter passed outside the MBA91 branch",
        )


if __name__ == "__main__":
    unittest.main()
