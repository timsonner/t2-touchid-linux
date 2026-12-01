# SPDX-License-Identifier: GPL-2.0-only
"""Fail tracked text that still carries machine or identity identifiers.

The allowlist next to this file names the exceptions. Findings report a
class and a location. They do not echo the matched text.
"""

from __future__ import annotations

import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path


UUID_RE = re.compile(
    r"[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-"
    r"[0-9a-fA-F]{4}-[0-9a-fA-F]{12}"
)
PREFIX_RE = re.compile(r"[0-9a-fA-F]{8}-(?:\u2026|\.\.\.)")
HOME_RE = re.compile(r"/(?:home|Users)/([A-Za-z_][A-Za-z0-9._-]*)")
SENTINEL_SOURCES = (
    ("src/t2_bridge_wire.py", "BIOMETRIC_NIL_OUTPUT_SENTINEL"),
    (
        "tools/mba91-aks-macos-capture/sanitize-bridgexpc-pcap.py",
        "NIL_OUTPUT_SENTINEL",
    ),
)
ASSIGNMENT_RE = re.compile(
    r"^([A-Z][A-Z0-9_]*)\s*=\s*"
    r"""["']([0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-"""
    r"""[0-9a-fA-F]{4}-[0-9a-fA-F]{12})["']\s*$"""
)
PLAN_MARKERS = ("consolidation-plan", "mba91-privacy-scrub-plan")
CONTEXT_BEFORE = 3
CONTEXT_AFTER = 1


@dataclass(frozen=True)
class Finding:
    kind: str
    path: str
    line: int


@dataclass(frozen=True)
class Rules:
    exact_uuids: frozenset[str]
    uuid_dirs: tuple[str, ...]
    uuid_files: frozenset[str]
    context_files: frozenset[str]
    context_words: tuple[str, ...]
    hostnames: tuple[str, ...]
    ignored: frozenset[str]


def repo_root() -> Path:
    return Path(__file__).resolve().parents[1]


def load_rules(root: Path) -> Rules:
    """Load the allowlist and the nil-output sentinel constant."""
    path = root / "tools" / "privacy-allowlist.txt"
    exact: set[str] = set()
    uuid_dirs: list[str] = []
    uuid_files: set[str] = set()
    context_files: set[str] = set()
    context_words: list[str] = []
    hostnames: list[str] = []
    ignored = {
        "tools/privacy-check.sh",
        "tools/privacy-allowlist.txt",
    }
    if not path.is_file():
        raise SystemExit("privacy-check: allowlist missing")
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        key, _, rest = line.partition(" ")
        rest = rest.strip()
        if key == "exact-uuid":
            _require(rest, key)
            exact.add(rest.lower())
        elif key == "uuid-dir":
            _require(rest, key)
            uuid_dirs.append(rest.strip("/"))
        elif key == "uuid-file":
            _require(rest, key)
            uuid_files.add(rest)
        elif key == "context-file":
            _require(rest, key)
            context_files.add(rest)
        elif key == "context-word":
            _require(rest, key)
            context_words.append(rest.lower())
        elif key == "forbid-hostname":
            _require(rest, key)
            hostnames.append(rest)
        elif key == "ignore":
            _require(rest, key)
            ignored.add(rest)
        else:
            raise SystemExit(f"privacy-check: unknown allowlist rule {key}")
    exact.update(_sentinel_uuids(root))
    if not hostnames:
        raise SystemExit("privacy-check: hostname list is empty")
    return Rules(
        exact_uuids=frozenset(exact),
        uuid_dirs=tuple(uuid_dirs),
        uuid_files=frozenset(uuid_files),
        context_files=frozenset(context_files),
        context_words=tuple(context_words),
        hostnames=tuple(hostnames),
        ignored=frozenset(ignored),
    )


def _require(value: str, key: str) -> None:
    if not value:
        raise SystemExit(f"privacy-check: empty allowlist rule {key}")


def _sentinel_uuids(root: Path) -> set[str]:
    found: set[str] = set()
    for rel, name in SENTINEL_SOURCES:
        text = (root / rel).read_text(encoding="utf-8")
        value = None
        for line in text.splitlines():
            match = ASSIGNMENT_RE.match(line.strip())
            if match and match.group(1) == name:
                value = match.group(2).lower()
                break
        if value is None:
            raise SystemExit(
                f"privacy-check: missing sentinel assignment in {rel}"
            )
        found.add(value)
    if len(found) != 1:
        raise SystemExit(
            "privacy-check: nil-output sentinel constants disagree"
        )
    return found


def _ignored(relpath: str, rules: Rules) -> bool:
    relpath = relpath.replace("\\", "/")
    if relpath in rules.ignored:
        return True
    lowered = relpath.lower()
    return any(marker in lowered for marker in PLAN_MARKERS)


def _under_dir(relpath: str, prefix: str) -> bool:
    return relpath == prefix or relpath.startswith(prefix + "/")


def _uuid_file_exempt(relpath: str, rules: Rules) -> bool:
    if relpath in rules.uuid_files:
        return True
    return any(_under_dir(relpath, prefix) for prefix in rules.uuid_dirs)


def _context_allows(
    relpath: str, lines: list[str], line_number: int, rules: Rules
) -> bool:
    index = line_number - 1
    if any(word in lines[index].lower() for word in rules.context_words):
        return True
    if relpath not in rules.context_files:
        return False
    start = max(0, index - CONTEXT_BEFORE)
    end = min(len(lines), index + CONTEXT_AFTER + 1)
    window = "\n".join(lines[start:end]).lower()
    return any(word in window for word in rules.context_words)


def scan_text(relpath: str, text: str, rules: Rules) -> list[Finding]:
    """Return identifier findings for one tracked text file."""
    relpath = relpath.replace("\\", "/")
    if _ignored(relpath, rules):
        return []
    findings: list[Finding] = []
    lines = text.splitlines()
    exempt = _uuid_file_exempt(relpath, rules)
    for number, line in enumerate(lines, 1):
        if any(name in line for name in rules.hostnames):
            findings.append(Finding("hostname", relpath, number))
        if HOME_RE.search(line):
            findings.append(Finding("home-path", relpath, number))
        if exempt:
            continue
        if any(
            match.group(0).lower() not in rules.exact_uuids
            and not _context_allows(relpath, lines, number, rules)
            for match in UUID_RE.finditer(line)
        ):
            findings.append(Finding("canonical-uuid", relpath, number))
        if PREFIX_RE.search(line) and not _context_allows(
            relpath, lines, number, rules
        ):
            findings.append(Finding("uuid-prefix", relpath, number))
    return findings


def scan_repository(root: Path, rules: Rules) -> list[Finding]:
    """Scan the git index and worktree paths that are already tracked."""
    listed = subprocess.check_output(
        ["git", "ls-files", "-z"], cwd=root, text=True
    )
    findings: list[Finding] = []
    for rel in listed.split("\0"):
        if not rel or _ignored(rel, rules):
            continue
        path = root / rel
        if not path.is_file():
            continue
        data = path.read_bytes()
        if b"\0" in data:
            continue
        text = data.decode("utf-8", errors="replace")
        findings.extend(scan_text(rel, text, rules))
    return findings


def main() -> int:
    root = repo_root()
    rules = load_rules(root)
    findings = scan_repository(root, rules)
    for finding in findings:
        print(
            f"privacy-check: {finding.kind} {finding.path}:{finding.line}",
            file=sys.stderr,
        )
    if findings:
        print(
            f"privacy-check: {len(findings)} identifier match(es).",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
