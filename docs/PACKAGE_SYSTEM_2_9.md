# Mellow Package System 2.9

Status: usable for local development, self-hosted registries, and the deployed
public registry at
`https://mellow-public-registry.jirayut-wh.workers.dev`.

## Package format

- Preferred manifest: `mellow.toml`
- Compatibility manifest: `mellow.pkg.json`
- Archive: deterministic ZIP-compatible `.mpkg`
- Project lockfile: `mellow.lock`
- Import map: `.mellow_imports.json`
- Runtime map: `.mellow_runtime.json`
- Alias map: `.mellow_aliases.json`

Packages declare a name, version, entry file, metadata, visibility, and
dependencies. Version constraints support exact versions, `*`, `latest`, `^`,
`~`, comparison operators, and comma-separated constraints.

Creator metadata is first-class. Set `authors` in `mellow.toml` or
`mellow.pkg.json`; the CLI also accepts `mellow pkg init --author "Name"`.
Search, info, install, publish, and installed-package lists display the package
creator. Older packages without author metadata display `unknown`.

Registry metadata now includes ecosystem fields when available:

- `downloads`
- `published_at`
- `license`
- `keywords`
- `badges` such as `official`, `verified`, and `deprecated`
- package signature metadata from `/signature`

## Storage and resolution

Resolution uses this order:

1. project-local installed packages
2. local registry packages
3. bundled starter packages
4. configured remote registry

The default project-local layout is:

```text
mellow_packages/
  installed/<name>/current/
  registry/<name>/<version>/
```

User configuration, cached archives, and signing keys live under
`~/.mellow/` by default. Set `MELLOW_CONFIG_DIR` to isolate them.

## Main commands

```bash
mellow pkg init ./my-package --name my-package --author "Your Name"
mellow pkg build ./my-package
mellow pkg publish ./my-package
mellow pkg install my-package
mellow pkg publish ./my-package --online

mellow registry https://registry.example.com
mellow login --token TOKEN
mellow search my-package
mellow info my-package
mellow author "Your Name"
mellow profile "Your Name"
mellow verify my-package
mellow trust "Mellow Code Team"
mellow verify --strict my-package
mellow signature my-package
mellow publish ./my-package
mellow install my-package --project-dir .

mellow add my-package
mellow remove my-package
mellow update --check
mellow update my-package
mellow update --all
mellow uninstall my-package

mellow seed-core ./packages
mellow sync-imports .
mellow resolve-runtime .
mellow diagnose-imports .
```

Use `--online` with the grouped `mellow pkg publish/install` commands. The
top-level `publish`, `install`, `search`, and auth commands use the configured
remote registry directly.

## Current capabilities

- local and HTTP registry publish, search, install, and authentication
- recursive dependency installation
- lockfile and project-local installs
- package cache and SHA-256 archive verification
- Ed25519 manifest signing when the `security` extra is installed
- namespace ownership enforcement in the registry implementation
- private package visibility with registry authentication
- package aliases, autocomplete suggestions, and import diagnostics
- automatic runtime/import map generation
- archive path-traversal protection
- creator/author metadata shown in package search, info, install, publish, and list output
- author/profile package listings
- checksum/signature verification with `mellow verify` and `mellow signature`
- local creator trust policy with `mellow trust` and strict signature verification
- update planning with `mellow update --check`, targeted updates, and lockfile refresh
- registry browse page at `/packages?q=<query>`
- registry package detail pages at `/packages/<name>`
- package badges, downloads, publication time, license, and keywords

## Bundled package sets

Starter packages include:

`core-ai`, `core-canvas`, `core-collections`, `core-data`, `core-gamekit`, `core-http`,
`core-json`, `core-ledger`, `core-math`, `core-mmg`, `core-money`,
`core-print`, `core-save`, `core-storage`, `core-strings`, `core-time`,
`core-window`, and `core-workflow`.

The local registry also contains `core-melv` and `core-sm`. `core-melv` now has
a complete starter manifest for the dependency-free MELV2 path. `core-sm`
documents the `.sm` Smallless codec exposed by `mellow sm pack/inspect/unpack`;
it still needs a complete starter manifest before joining the starter package
set.

The default `mellow new` set is intentionally smaller: `core-print`,
`core-strings`, `core-collections`, `core-math`, `core-json`, and `core-time`.
Use presets such as `app`, `automation`, `finance`, `data`, `ai-agent`,
`gamekit`, and `api-webhook` to opt into domain packages.

## Native readiness audit

Official runtime packages expose Mellow package APIs and call native host
modules for runtime work. Use the audit gate before release:

```bash
mellow pkg audit
mellow package-audit --json
```

By default this checks `starter_packages/` plus the latest local-registry
version of each package. Use `--all-versions` when intentionally auditing old
legacy registry versions too.

The scoped standard-library package set contains:

`@mellow/std-ai`, `@mellow/std-console`, `@mellow/std-game`,
`@mellow/std-http`, `@mellow/std-json`, and `@mellow/std-storage`.

## Native package tooling

The standalone C binary (`native/standalone/src/mellowrt_pkg.c`) implements the
local workflow and the remote registry paths with no Python dependency:

```bash
mellow pkg init ./my-package --name my-package --author "Your Name"
mellow pkg publish ./my-package
mellow pkg install my-package[@version] [--project-dir DIR] [--no-deps]
mellow pkg list [--project-dir DIR]
mellow pkg search QUERY [--registry URL]
mellow pkg info NAME [--registry URL]
mellow pkg update [NAME] [--check] [--all] [--project-dir DIR] [--no-deps]
mellow pkg add NAME [--alias A] [--project-dir DIR] [--no-deps]
mellow pkg remove NAME [--project-dir DIR]
mellow pkg uninstall NAME [--project-dir DIR]
mellow pkg login --token TOKEN | --username U --password P
mellow pkg whoami [--registry URL]
mellow pkg registry URL
mellow pkg logout
```

`install`, `add`, `remove`, `uninstall`, `search`, `info`, `update`, `publish`,
`login`, `whoami`, `registry`, and `logout` also work as top-level verbs. The
native commands read and write the same `mellow.toml`, `mellow.pkg.json`,
`mellow.lock`, and `.mellow_aliases.json` formats as the Python reference,
including recursive dependency installs, `^`/`~`/range version selection, and
creator metadata.

`search` and `info` check the local registry first and then query the configured
registry over HTTP(S). The registry URL resolves in this order:
`--registry`, `MELLOW_REGISTRY_URL`, the `registry` key in
`$MELLOW_CONFIG_DIR/config.json` (default `~/.mellow/config.json`), then the
public registry. Tokens come from `MELLOW_PUBLISH_TOKEN` /
`MELLOW_REGISTRY_TOKEN` or the `auth` map in the same config file.

That config file is also written natively. `pkg registry URL` stores the default
URL with trailing slashes trimmed, `pkg login --token` probes
`/api/v1/auth/whoami` before saving anything (a rejected token leaves the file
untouched and prints the same hint as the Python client), `pkg login
--username/--password` posts to `/api/v1/auth/login` and saves the token it
returns, `pkg whoami` reads the saved token back, and `pkg logout` clears only
that registry's entry. Bytes match `json.dumps(cfg, indent=2)`: same key order,
trailing newline, and any key the native client does not use survives the
rewrite, so a token saved by either client is readable by the other.

Transport is native on every build: plain HTTP uses a raw-socket HTTP/1.1
client, HTTPS uses WinHTTP on Windows (loaded at call time) or libcurl on POSIX
when CMake finds it. A POSIX build without libcurl still serves `http://`
registries and reports a clear error for `https://`; `MELLOW_HTTP_TIMEOUT`
bounds connects and reads. Every transport sends `GET` or `POST` with a JSON
body. The plain HTTP client decodes chunked bodies and
follows up to three absolute redirects for `GET` only, matching header names
from the start of each line so `Content-Location` cannot be read as `Location`;
a `POST` that redirects is reported rather than silently re-issued.

Installs resolve from the local registry plus bundled `starter_packages/` first.
When neither has the package, the native client asks the configured registry for
its version list, picks the version the spec allows, reads the archive digest
from `/versions/<version>`, reuses `~/.mellow/cache/packages/<name>/<version>.mpkg`
when that digest matches, and otherwise downloads and caches the archive. The
cache path, the digest check, and the unpacked layout match the Python client, so
`mellow pkg install <name>` and `python -m mellowlang pkg install <name>` leave the
same `current/package/`, `current/package.mpkg`, `current/manifest.json` and the
same `sha256` in `mellow.lock`. The `.mpkg` reader is the C DEFLATE inflate in
`mellowrt_pkg_zip*.inc`: it validates every central-directory name before writing
any file (so `../` and absolute entries fail with `unsafe archive entry`, exactly
like the Python reader), checks each entry against its stored CRC-32, sizes output
from the declared uncompressed length, and refuses ZIP64 and methods other than
stored and deflate. A failed unpack removes the half-written package folder.

`mellow pkg update` plans the way `package_update_plan()` does. With a name it
checks that package; otherwise it takes the lockfile's `root.dependencies`, and
falls back to whatever is installed under the project; `--all` adds root deps
that are not installed yet. The current version comes from the installed
`current/manifest.json`, then the lock's `packages` entry, and a package needs an
update when the registry's latest version is greater under the same
first-three-numeric-component comparison. `--check` prints `[UPDATE]`/`[OK]`
rows and leaves the tree alone; without it the planner prints the planned rows,
reinstalls each newer version straight from the registry with its dependencies
(the local registry is bypassed, as in Python), prints every package that landed,
and ends with the lockfile path. A package the registry does not know stays in
the plan as an `OK` row, so a stale name never fails the command.

`mellow pkg publish <dir> --online` needs no Python either. The C client reads the
manifest, embeds the package documents into the `readme` and `changelog` fields the
way `publish_remote()` does — `README.md`/`README.txt`/`README`,
`CHANGELOG.md`/`CHANGES.md`/`CHANGELOG.txt`, newlines normalized to LF, cut at
131072 characters — walks the tree with the same ignore list, writes the archive
with the ZIP writer in `mellowrt_pkg_zip_part4.inc`, and `POST`s
`manifest`, `filename`, `archive_b64` and `sha256` to `/api/v1/packages/publish`.
Entries are stored uncompressed (method 0) under a fixed 1980-01-01 timestamp, so
nothing in the archive depends on the local clock and every reader — Python's
`zipfile` included — accepts it. A `@owner/pkg` name is checked against
`/api/v1/auth/whoami` before the upload, and the token comes from the config file
`pkg login` writes.
Password login needs a registry that
implements `/api/v1/auth/login`: the reference server in
`src/mellowlang/registry/` does, the public Cloudflare Worker does not, so
`pkg login --token` is the path that works against the deployed registry.

## Publishing an update

1. Change the package version in `mellow.toml`.
2. Keep `mellow.pkg.json` synchronized when the compatibility manifest exists.
3. Run the package tests and build the archive.
   The CI release gate also checks manifest synchronization, archive safety,
   signature verification, and a clean install smoke test:

   ```bash
   python scripts/package_release_gate.py
   ```
4. Publish to a local registry first.
5. Publish the same immutable version to the configured remote registry.

Registries reject overwriting an existing version. Publish a new patch, minor,
or major version instead.

## Known boundaries

- Package tooling is split only by signing: local init/publish/install/list/
  search/info/update/add/remove run natively in the standalone C binary, and the
  native commands talk to remote registries over HTTP(S) — reading and searching,
  downloading, verifying and unpacking `.mpkg` archives during install, publishing
  an archive with `pkg publish <dir> --online`, planning and applying updates with
  `pkg update`, and the registry identity commands that write
  `$MELLOW_CONFIG_DIR/config.json`. Manifest signing remains Python-only.
- The repository registry server is suitable for development and self-hosting;
  production deployment still needs durable database/object storage,
  operational monitoring, backups, rate limiting, and key rotation.
- Package signing is optional rather than mandatory.
- `core-sm` needs a complete starter manifest and package-level tests before
  joining the starter package set. The underlying `.sm` codec is implemented in
  native C under `native/sm/` with a CLI wrapper in `src/mellowlang/sm_codec.py`.
