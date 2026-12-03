"""Recorded outputs for native tests that used to compare against the Python
reference engine.

The Python engine has been removed from the repository, so the parity suites
became regression suites: the expectations were recorded once and now live in
``tests/native/golden/<module>.json``.

Regenerating (needs a checkout that still has ``src/mellowlang``, e.g.
``git archive <old-commit> src/mellowlang`` unpacked somewhere)::

    MELLOW_RECORD_GOLDEN=1 PYTHONPATH=/path/to/old/src python -m pytest tests/native
"""

from __future__ import annotations

import hashlib
import json
import os
import re
from pathlib import Path

GOLDEN_DIR = Path(__file__).resolve().parent / "golden"
RECORDING = os.environ.get("MELLOW_RECORD_GOLDEN") == "1"

# Test servers bind an ephemeral port, so the source text changes every run.
_LOCAL_ADDR = re.compile(r"(?:127\.0\.0\.1|localhost):\d+")


def _key(source: str, params: dict) -> str:
    payload = json.dumps(
        {
            "source": _LOCAL_ADDR.sub("<local>", source),
            "params": {
                k: (_LOCAL_ADDR.sub("<local>", v) if isinstance(v, str) else v)
                for k, v in params.items()
            },
        },
        sort_keys=True,
        ensure_ascii=False,
    )
    return hashlib.sha256(payload.encode("utf-8")).hexdigest()[:32]


def _path(module: str) -> Path:
    return GOLDEN_DIR / f"{module}.json"


def _load(module: str) -> dict[str, str]:
    path = _path(module)
    if not path.exists():
        return {}
    return json.loads(path.read_text(encoding="utf-8"))


def expect(module: str, source: str, params: dict | None = None, compute=None) -> str:
    """Return the recorded output, recording it on demand during regeneration."""
    params = params or {}
    data = _load(module)
    key = _key(source, params)
    if key in data:
        return data[key]
    if RECORDING and compute is not None:
        output = compute()
        data[key] = output
        GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
        _path(module).write_text(
            json.dumps(data, ensure_ascii=False, indent=1, sort_keys=True),
            encoding="utf-8",
        )
        return output
    raise AssertionError(
        f"no recorded output for {module} (params={params}).\n"
        "Regenerate with MELLOW_RECORD_GOLDEN=1 and the old src/mellowlang on PYTHONPATH."
    )
