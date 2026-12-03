"""Native C support for `try` / `catch` / `finally`.

The Python IR lowering has always handled these blocks, but the native
compiler treated them as unknown variables, so `bin/mellow` refused to run a
documented construct.  The native implementation uses a setjmp/longjmp handler
stack (MOP_TRY_BEGIN / MOP_TRY_END / MOP_RETHROW) with the handler snapshot
restored before control reaches the catch or finally block.

The cases below pin the observable semantics:

* catch receives the human-readable message, not the internal error code,
* finally runs on the normal path, on the error path, and on `return`,
* an error raised inside `catch`/`finally` propagates to the enclosing try,
* handlers belonging to frames that already returned never catch anything,
* `break`/`continue` across a `finally` is rejected at compile time because
  the native backend cannot yet run cleanup code on that jump.
"""

from __future__ import annotations

import subprocess
import textwrap
from pathlib import Path

import pytest


def _run_native(binary: Path, source: str, cwd: Path) -> subprocess.CompletedProcess[str]:
    script = cwd / "case.mellow"
    script.write_text(textwrap.dedent(source).lstrip("\n"), encoding="utf-8")
    return subprocess.run(
        [str(binary), "run", str(script)],
        capture_output=True,
        text=True,
        cwd=cwd,
        check=False,
    )


def _stdout(binary: Path, source: str, cwd: Path) -> str:
    result = _run_native(binary, source, cwd)
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


CASES = {
    "catch_reports_readable_message": (
        """
        try:
            let x = 1 / 0
        catch err:
            print("caught: " + err)
        """,
        "caught: division by zero\n",
    ),
    "catch_and_finally": (
        """
        try:
            print("body")
            let x = 1 / 0
        catch err:
            print("caught: " + err)
        finally:
            print("finally")
        """,
        "body\ncaught: division by zero\nfinally\n",
    ),
    "bare_catch_with_finally": (
        """
        try:
            let y = 10 / 0
        catch:
            print("caught bare")
        finally:
            print("cleanup")
        """,
        "caught bare\ncleanup\n",
    ),
    "finally_only_on_success": (
        """
        try:
            print("ok")
        finally:
            print("finally ran")
        """,
        "ok\nfinally ran\n",
    ),
    "caller_catches_callee_error": (
        """
        def risky():
            let z = 5 / 0
            return 1

        try:
            risky()
        catch err:
            print("caller caught: " + err)
        """,
        "caller caught: division by zero\n",
    ),
    "nested_try_inner_handles": (
        """
        try:
            try:
                let a = 1 / 0
            catch inner:
                print("inner: " + inner)
            print("after inner")
        catch outer:
            print("outer: " + outer)
        """,
        "inner: division by zero\nafter inner\n",
    ),
    "finally_in_callee_then_rethrow": (
        """
        def f():
            try:
                let q = 1 / 0
            finally:
                print("inner finally")

        try:
            f()
        catch e:
            print("outer caught: " + e)
        """,
        "inner finally\nouter caught: division by zero\n",
    ),
    "return_runs_finally": (
        """
        def g():
            try:
                return 1
            finally:
                print("finally ran")

        print(g())
        """,
        "finally ran\n1\n",
    ),
    "return_inside_catch": (
        """
        def k():
            try:
                let v = 1 / 0
            catch e:
                return 42

        print(k())
        """,
        "42\n",
    ),
    "nested_finally_with_return": (
        """
        def h():
            try:
                try:
                    return 7
                finally:
                    print("inner fin")
            finally:
                print("outer fin")

        print(h())
        """,
        "inner fin\nouter fin\n7\n",
    ),
    "error_inside_finally_reaches_outer": (
        """
        try:
            try:
                print("a")
            finally:
                let w = 1 / 0
        catch e:
            print("outer got: " + e)
        """,
        "a\nouter got: division by zero\n",
    ),
    "error_inside_catch_reaches_outer": (
        """
        try:
            try:
                let x = 1 / 0
            catch e:
                let y = 2 / 0
        catch outer:
            print("outer: " + outer)
        """,
        "outer: division by zero\n",
    ),
    "finally_unwinds_across_frames": (
        """
        def rec(n):
            if n == 0:
                let x = 1 / 0
            try:
                rec(n - 1)
            finally:
                print("unwind " + str(n))

        try:
            rec(3)
        catch e:
            print("top: " + e)
        """,
        "unwind 1\nunwind 2\nunwind 3\ntop: division by zero\n",
    ),
    "handler_does_not_leak_into_next_try": (
        """
        try:
            let a = 1 / 0
        catch e:
            print("first: " + e)

        try:
            print("no error here")
        catch e:
            print("should not print: " + e)
        print("done")
        """,
        "first: division by zero\nno error here\ndone\n",
    ),
    "loop_inside_try_completes": (
        """
        let total = 0
        try:
            for i in range(2000):
                total = total + i
        catch e:
            print("err")
        print(total)
        """,
        "1999000\n",
    ),
    "repeated_catch_reuses_handlers": (
        """
        let caught = 0
        for i in range(10000):
            try:
                let x = 1 / 0
            catch e:
                caught = caught + 1
        print(caught)
        """,
        "10000\n",
    ),
}


@pytest.mark.parametrize("name", sorted(CASES))
def test_try_catch_semantics(name: str, native_binary: Path, tmp_path: Path) -> None:
    source, expected = CASES[name]
    assert _stdout(native_binary, source, tmp_path) == expected


def test_break_across_finally_is_rejected(native_binary: Path, tmp_path: Path) -> None:
    result = _run_native(
        native_binary,
        """
        for i in range(3):
            try:
                if i == 1:
                    break
                print(i)
            finally:
                print("fin")
        """,
        tmp_path,
    )
    assert result.returncode != 0
    assert "break inside try is not supported" in (result.stderr + result.stdout)


def test_continue_across_finally_is_rejected(native_binary: Path, tmp_path: Path) -> None:
    result = _run_native(
        native_binary,
        """
        for i in range(3):
            try:
                if i == 1:
                    continue
                print(i)
            finally:
                print("fin")
        """,
        tmp_path,
    )
    assert result.returncode != 0
    assert "continue inside try is not supported" in (result.stderr + result.stdout)
