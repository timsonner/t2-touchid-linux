# SPDX-License-Identifier: GPL-2.0-only
"""Operator-private directory for research probe journals."""

from __future__ import annotations

import os
from pathlib import Path


def operator_private_root() -> Path:
    """Return ``T2_PRIVATE_DIR`` with no home-directory default.

    Raises ``ValueError`` when the variable is unset or empty. Callers
    compare the result with ``Path.resolve().parents``.
    """
    raw = os.environ.get("T2_PRIVATE_DIR", "").strip()
    if not raw:
        raise ValueError(
            "T2_PRIVATE_DIR is unset or empty; "
            "set it to operator-private storage"
        )
    return Path(raw).resolve()
