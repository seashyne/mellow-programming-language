# Testing MellowLang

This repo uses **pytest** for automated tests. The tests only need Python as a
runner: every case drives the compiled `bin/mellow` binary as a subprocess.

## Prepare

```bash
scripts/build-native.sh --release --out bin/mellow
python -m pip install pytest
```

## Run all tests

From the project root:

```bash
python -m pytest -q
```

If you want verbose output:

```bash
python -m pytest -vv
```

## Run a single test file

```bash
python -m pytest -q tests/native/test_native_try_catch.py
```

## Run a single test by name

```bash
python -m pytest -q -k doctor
```

## Syntax check (CLI)

```bash
mellow check path/to/file.mellow
```

`mellow fmt` was part of the removed Python tooling layer.

## Golden output

Language behaviour is pinned by `tests/native/_golden.py`: each case declares a
module and source, and the expected stdout lives in
`tests/native/golden/<module>.json`, keyed by a hash of the source.

The expectations were recorded from the old Python engine before it was deleted,
so re-recording needs that engine back:

```bash
git archive <old-commit> src/mellowlang | tar -x -C /tmp/pyref
MELLOW_RECORD_GOLDEN=1 PYTHONPATH=/tmp/pyref python -m pytest -q tests/native
```

Without the old engine, update the affected JSON entry by hand from the output
the failing test prints. Read the diff before committing: recording accepts
whatever the reference printed.

## Golden tests for error messages

Error output is part of Mellow's UX. When changing error formatting,
add or update a **golden test**.

Pattern used in this repo:

1. Arrange: provide a small `.mellow` source string (or temp file).
2. Act: compile/run and capture the formatted error text.
3. Assert: compare against an expected multi-line string.

Tips:
- Always include `file:line:col`
- Always include the code frame with `>` and `^`
- Keep expected outputs stable across platforms (avoid absolute paths)

## Spec tests ("must error" rules)

When a language rule requires an error, add a test that asserts:

- the error **kind** (SYNTAX / RUNTIME / SANDBOX)
- the **error id** (if applicable)
- the **location** (line/col)
- a short, stable message fragment

This makes refactors safe and keeps v1.x backwards-compatible.
