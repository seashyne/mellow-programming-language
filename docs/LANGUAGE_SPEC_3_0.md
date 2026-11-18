# Mellow Programming Language Specification 3.0

Status: **Normative for the Mellow v3.0.0 Language Stability Release**

This document is the normative v3 specification. The frozen v2.9 baseline
remains available as `docs/LANGUAGE_SPEC_2_9.md` for historical conformance.

## 1. Stability Model

Every language feature must be classified:

- `core`: stable, portable, and release-gated.
- `extended`: supported but outside the minimum portable profile.
- `experimental`: available for feedback; behavior may change.

A feature is not stable unless it has:

1. a spec entry,
2. an automated test,
3. user-facing documentation.

## 2. Core Profile

The v3 Core Profile starts from the frozen 2.9 Core Profile:

- UTF-8 `.mellow` source files
- indentation blocks using four spaces
- `let` and `keep` declarations
- assignment
- `def` functions and `return`
- `if` / `else`
- `while`
- `for ... in range(...)`
- list and map literals
- indexing
- arithmetic, comparison, and boolean operators
- `true`, `false`, and `none`
- standard built-ins listed in `spec/mellow-2.9-core.json`

### Iteration and expression rules

- `for <name> in range(stop)`, `range(start, stop)`, and
  `range(start, stop, step)` are the only counted-loop forms.
- `step` defaults to `1`. A literal `0` step is a syntax error with the message
  `range: step cannot be 0`.
- A positive step continues while the counter is below `stop`; a negative step
  continues while it is above `stop`. `range(5, 0, -1)` yields `5, 4, 3, 2, 1`.
- `for <name> in <list>` yields items in index order and
  `for <name> in <string>` yields one-character strings in order.
- `**` is right-associative (`2 ** 3 ** 2` is `512`) and binds tighter than
  multiplication. Unary minus binds tighter than `**`, so `-2 ** 2` is `4`.
- String literals decode `\n`, `\r`, `\t`, `\\`, `\"`, `\'`, and `\uXXXX`; any
  other backslash escape keeps the escaped character and drops the backslash.
- A tab in leading indentation counts as four columns. Mixing tabs and spaces at
  one block level is accepted only when both spell the same column width;
  otherwise the parser reports `unexpected indentation`.
- Identifiers may be up to 128 characters long.

## 3. Extended Profile

The Extended Profile may include:

- package imports: `use <package> as <alias>` and `need <package> as <alias>`
- host modules through `get module.function(...)`
- package registry commands
- interop through the `interop` host module
- framework packages

Extended features must have docs and tests, but may depend on host runtime
capabilities.

## 4. Experimental Profile

The following areas are experimental until promoted:

- agent runtime and hosted platform
- MMG/video runtimes
- desktop runtime beyond documented declarative subsets
- standalone image loading beyond the stable core
- native runtime features marked partial in `docs/RUNTIME_PARITY_3_0.md`

## 5. Runtime Contract

Python VM is the reference implementation. Native C is the default runtime
direction. Any behavior difference must be listed in
`docs/RUNTIME_PARITY_3_0.md`.

## 6. Package And Interop Contract

Package and interop behavior is part of the platform, not the minimal language
grammar.

- Packages must use versioned manifests and lockfiles.
- Registry installs must validate checksums when available.
- Interop must be deny-by-default and allowlisted by command.
- Interop uses JSON stdin/stdout; shell execution is not stable.

## 7. Conformance

The v3 release gate is:

```powershell
py -3.11 -m pytest -q tests/core tests/language -p no:cacheprovider
```

Package ecosystem smoke:

```powershell
.\scripts\test-v3-stability.ps1
```
