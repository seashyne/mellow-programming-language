"""Tier 4 - Application 01: Standalone Compiled Financial Ledger Accounting Application."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m4_build_available,
    make_clean_env,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "APP01"
MILESTONE = Milestone.M4


def test_app01_standalone_ledger_accounting_system():
    """Verify compiling and executing an end-to-end financial accounting system producing verified ledger reports."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "ledger_main.mellow"
        src.write_text("""
# Create double-entry ledger book
let book = ledger_create("USD")

# Post initial funding: Debit Cash 1000, Credit Equity 1000
book = ledger_post(book, "TX1001", [
    {"account": "Assets:Cash", "debit": "1000", "credit": "0"},
    {"account": "Equity:Capital", "debit": "0", "credit": "1000"}
])

# Post operational expense: Debit Expense 250, Credit Cash 250
book = ledger_post(book, "TX1002", [
    {"account": "Expenses:Hosting", "debit": "250", "credit": "0"},
    {"account": "Assets:Cash", "debit": "0", "credit": "250"}
])

# Verify ledger mathematical invariance
let is_valid = ledger_verify(book)
let cash_bal = ledger_balance(book, "Assets:Cash")
let exp_bal = ledger_balance(book, "Expenses:Hosting")

print("LEDGER_VALID=" + is_valid)
print("CASH=" + money_amount(cash_bal))
print("EXPENSE=" + money_amount(exp_bal))
""", encoding="utf-8")

        out_exe = sb / "ledger_app.exe"
        rc_bld, _, err_bld, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc_bld, 0, f"Build failed: {err_bld}")

        clean_env = make_clean_env()
        rc_run, out_run, err_run, _ = run_command([out_exe], env=clean_env, cwd=sb)
        assert_exit_code(rc_run, 0, f"Run failed: {err_run}")

        assert_stdout_contains(out_run, "LEDGER_VALID=true")
        assert_stdout_contains(out_run, "CASH=750")
        assert_stdout_contains(out_run, "EXPENSE=250")
