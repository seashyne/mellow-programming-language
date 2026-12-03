# Registry Quickstart (Windows)

Run from the project root.

The CLI is a native binary; build it once if `bin\mellow.exe` is missing:

```powershell
sh scripts/build-native.sh --out bin/mellow
```

Then point the client at your registry and log in:

```powershell
.\mellow.ps1 pkg registry https://your-worker.workers.dev
.\mellow.ps1 pkg login --token your-token
.\mellow.ps1 pkg whoami
```

If `mellow.exe` is already on `PATH`, the same commands work without the
`.\mellow.ps1` prefix.

Remote registries are reached over HTTPS. Windows builds use WinHTTP, so HTTPS
works without extra packages; on Linux and macOS the build needs libcurl (the
CMake build detects it, `scripts/build-native.sh` links it when the headers are
installed).
