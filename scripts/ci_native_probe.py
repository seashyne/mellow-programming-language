"""Smoke probe for the native CLI used by CI.

Runs a tiny arithmetic script through the compiled binary and asserts the
bytecode VM produced the expected value. This used to import the Python
package and inspect its native bridge; now it only needs the binary.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import tempfile
from pathlib import Path


SOURCE = """\
let score = 1
score = score + 4
print(score)
"""


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", default="build/standalone-x64/mellow")
    args = parser.parse_args()

    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(json.dumps({"ok": False, "error": f"binary not found: {binary}"}))
        return 1

    with tempfile.TemporaryDirectory() as tmp:
        script = Path(tmp) / "probe.mellow"
        script.write_text(SOURCE, encoding="utf-8")
        result = subprocess.run(
            [str(binary), "run", str(script)],
            capture_output=True,
            text=True,
            check=False,
        )

    payload = {
        "ok": result.returncode == 0 and result.stdout.strip() == "5",
        "binary": str(binary),
        "returncode": result.returncode,
        "stdout": result.stdout,
        "stderr": result.stderr,
    }
    print(json.dumps(payload, ensure_ascii=True, indent=2))
    return 0 if payload["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
