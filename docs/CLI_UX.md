# Mellow CLI UX

Mellow CLI should be easy first, complete second.

## Rules

- Use workflow verbs for common tasks: `run`, `check`, `build`, `export`.
- Use long options for modifiers, not primary workflows.
- Keep `mellow help` short enough to scan in one terminal screen.
- A bare script path is accepted as `mellow run <file>`.
- Runtime flags (`--seed`, `--allow-net`, `--data-*`, `--net-*`) may appear
  anywhere on the command line; they are stripped before the script sees its
  arguments.
- Exit codes stay stable: `0` success, `1` compile or runtime failure,
  `2` bad usage.

## Preferred Forms

```bash
mellow run app.mellow
mellow check app.mellow
mellow build app.mellow
mellow doctor
```

## Package Work

```bash
mellow pkg init .
mellow pkg install core-json
mellow pkg publish . --online
```

## Removed

`record`, `replay`, `test`, `fmt`, `modules`, `lsp`, `security audit`,
`release-gate`, `config`, `ask`, `assistant`, and `guide` belonged to the Python
CLI removed in 3.1.0. Use `mellow check` in CI instead of `mellow test`, and
`python3 -m pytest tests/native` for the release gate.
