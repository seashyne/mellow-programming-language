#!/usr/bin/env python3
"""Head-to-head benchmark: Mellow (VM / Cranelift JIT / Cranelift AOT) vs Rust (-O)."""

from __future__ import annotations

import os
import statistics
import subprocess
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent
WORKLOADS = ["mod_chain", "fib40", "mandelbrot", "sieve"]


def run_timed(cmd: list[str], repeats: int = 5) -> tuple[str, float]:
    # Warmup
    out = subprocess.check_output(cmd, text=True).strip()
    times: list[float] = []
    for _ in range(repeats):
        t0 = time.perf_counter()
        cur = subprocess.check_output(cmd, text=True).strip()
        dt = (time.perf_counter() - t0) * 1000.0
        if cur != out:
            raise RuntimeError(f"Output mismatch for {cmd}: {cur!r} != {out!r}")
        times.append(dt)
    return out, statistics.median(times)


def main() -> None:
    import sys
    fast = "--fast" in sys.argv
    reps = 3 if fast else 5
    vm_timeout = 2 if fast else 10
    with tempfile.TemporaryDirectory(prefix="mellow_vs_rust_") as tmp:
        tmp_dir = Path(tmp)
        print(f"{'Workload':<12} {'Output':<12} {'Rust -O':>10} {'Mellow AOT':>11} {'Mellow JIT':>11} {'Mellow VM':>11} {'AOT/Rust':>9} {'AOT Bin':>9} {'Rust Bin':>9}")
        print("-" * 104)

        for name in WORKLOADS:
            rs_src = ROOT / f"{name}.rs"
            ml_src = ROOT / f"{name}.mellow"
            rs_bin = tmp_dir / f"{name}_rs"
            ml_bin = tmp_dir / f"{name}_ml"

            subprocess.check_call(["rustc", "--edition", "2021", "-O", str(rs_src), "-o", str(rs_bin)])
            subprocess.check_call(["mellow", "build", "--aot-strict", str(ml_src), "-o", str(ml_bin)])

            rs_out, rs_ms = run_timed([str(rs_bin)], repeats=reps)
            aot_out, aot_ms = run_timed([str(ml_bin)], repeats=reps)
            jit_out, jit_ms = run_timed(["mellow", "run", "--jit-strict", str(ml_src)], repeats=reps)

            assert aot_out == rs_out, f"AOT mismatch on {name}: {aot_out} != {rs_out}"
            assert jit_out == rs_out, f"JIT mismatch on {name}: {jit_out} != {rs_out}"

            # Run VM once (cap timeout so 100M loops don't stall the suite)
            try:
                t0 = time.perf_counter()
                vm_out = subprocess.check_output(["mellow", "run", str(ml_src)], text=True, timeout=vm_timeout).strip()
                vm_ms = (time.perf_counter() - t0) * 1000.0
                assert vm_out == rs_out, f"VM mismatch on {name}: {vm_out} != {rs_out}"
                vm_str = f"{vm_ms:8.1f} ms"
            except subprocess.TimeoutExpired:
                vm_str = f">{vm_timeout * 1000} ms"

            ratio = aot_ms / rs_ms if rs_ms > 0 else 0.0
            aot_kb = os.path.getsize(ml_bin) / 1024.0
            rs_kb = os.path.getsize(rs_bin) / 1024.0

            print(
                f"{name:<12} {rs_out:<12} {rs_ms:7.1f} ms {aot_ms:8.1f} ms {jit_ms:8.1f} ms "
                f"{vm_str:>11} {ratio:8.2f}x {aot_kb:6.1f} KB {rs_kb:6.0f} KB"
            )


if __name__ == "__main__":
    main()
