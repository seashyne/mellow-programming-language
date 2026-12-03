# Release Checklist

For Mellow 2.9 and later, grammar or semantic changes must also:

- update the normative language specification
- update `spec/mellow-<version>-core.json`
- add golden conformance coverage under `tests/native`
- bump the language minor version unless the change is a semantics-preserving bug fix

Use this checklist before tagging a stable Mellow Programming Language release.

## Version

- [ ] `native/standalone/src/mellowrt_main_part1.inc` version string is updated
      (`--version` and `--help` read it).
- [ ] `README.md` title/version is updated.
- [ ] `CHANGELOG.md` has a dated entry.

## Quality Gate

- [ ] Native test suite passes:

  ```bash
  python3 -m pytest tests/native -q
  ```

- [ ] Native doctor runs without Python:

  ```powershell
  mellow doctor
  ```

- [ ] Native hello example runs:

  ```powershell
  mellow run examples\hello.mellow
  ```

## Native Runtime

- [ ] Standalone native runtime builds:

  ```powershell
  cmake -S native\standalone -B build\standalone-release -DCMAKE_BUILD_TYPE=Release
  cmake --build build\standalone-release --config Release
  ```

- [ ] Standalone native runtime smoke test passes:

  ```powershell
  .\build\standalone-release\Release\mellow.exe doctor
  .\build\standalone-release\Release\mellow.exe check examples\hello.mellow
  .\build\standalone-release\Release\mellow.exe run examples\hello.mellow
  ```

- [ ] GitHub Actions `native-build` passes, along with `native-x64`, `native-arm64`,
      `native-safety`, and `package-gate`.

## Native-first release pipeline

Mellow 2.9.6 and later ship native C artifacts from GitHub Actions.

To create a release from the current release branch:

```powershell
git tag vX.Y.Z
git push origin vX.Y.Z
```

The `release` workflow builds and uploads:

- `mellow-<version>-windows-x64.zip`
- `mellow-<version>-linux-x64.tar.gz`
- `mellow-<version>-linux-arm64.tar.gz`
- `mellow-<version>-macos-x64.tar.gz`
- `mellow-<version>-macos-arm64.tar.gz`
- `mellowlang-<version>.vsix`
- `mellowlang-<version>.tgz`
- `mellow-<version>-<target>.SHA256SUMS` for every native archive

Only tag pushes create a GitHub Release. To check packaging without publishing
a release, run the `release` workflow manually with `workflow_dispatch`.

Native archives include:

- `bin/mellow` or `bin/mellow.exe`
- `bin/mellowrt` or `bin/mellowrt.exe`
- `LICENSE`
- `NOTICE.md`
- `README.md`
- `INSTALL.md`
- the matching native install helper
- `share/mellow/starter_packages`
- `share/mellow/mellow_packages/registry`

Local packaging commands:

```powershell
.\scripts\package-native-release.ps1 -Version X.Y.Z -Target windows-x64
```

```sh
sh scripts/package-native-release.sh --version X.Y.Z --target linux-x64
sh scripts/package-native-release.sh --version X.Y.Z --target linux-arm64 --cc aarch64-linux-gnu-gcc --cmake-system-processor aarch64
```

## Branches

`main` is the integration branch. Each release gets its own short-lived
`dev/<version>` branch, created at the version bump:

```powershell
git switch main
git pull
git switch -c dev/2.9.11
```

- Open the release PR from `dev/<version>` into `main`.
- Delete the branch after it is merged, locally and on `origin`.
- Never rename a dev branch to follow the version and never carry one across
  releases; a branch per version keeps the PR diff scoped to that release.

## Git

- [ ] Working tree is clean.
- [ ] Release commit is on `main` or the active release branch.
- [ ] Tag created:

  ```powershell
  git tag vX.Y.Z
  git push origin vX.Y.Z
  ```

## Do Not Release

Do not include generated or local artifacts:

- `build/`
- `dist/`
- `.mellow/`
- `__pycache__/`
- `.pytest_cache/`
- `node_modules/`
- `*.pyd`, `*.pyc`, `*.exe`, `*.dll`
