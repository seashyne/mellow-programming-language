# MellowLang CLI (3.1.0)

MellowLang ใช้ CLI แบบ subcommand เพื่อให้คำสั่งชัดเจนและเหมาะกับ terminal,
editor และ CI ทั้งหมดอยู่ในไบนารี native C ตัวเดียว (`bin/mellow`)

## คำสั่งหลัก

```bash
mellow run <file>              # รันสคริปต์
mellow check <file>            # compile check อย่างเดียว
mellow build <file>            # compile เป็น native executable
mellow export <file>           # export เป็น shared library (C ABI)
mellow doctor                  # สถานะ runtime (เหมือน mellow status)
mellow --runtime-info          # JSON: architecture, backend, pointer bits
mellow --version
mellow help
```

`mellow <file>` ใช้ได้เหมือน `mellow run <file>`

## Package manager

```bash
mellow pkg init <dir> [--name N] [--entry F] [--author A]
mellow pkg install <name>[@version] [--project-dir DIR] [--no-deps]
mellow pkg list | search <q> | info <name> | update | remove <name>
mellow pkg publish <dir> [--online] [--registry URL] [--token TOKEN]
mellow pkg login --token T | --username U --password P
mellow pkg whoami | registry <url> | logout
mellow install <name>          # shorthand ของ pkg install จาก local registry
mellow add <name> [--alias A]
```

- local registry: `mellow_packages/registry`, `mellow_packages/installed`
- remote registry: `--registry`, `MELLOW_REGISTRY_URL`, หรือ `~/.mellow/config.json`
- registry ระยะไกลใช้ HTTPS ซึ่งต้อง build ด้วย libcurl (POSIX) หรือ WinHTTP (Windows)

## Server และ SM

```bash
mellow server serve <file.mellow> [--host 127.0.0.1] [--port 8787]
mellow sm pack <in> -o <out>       # pack เป็น SM3
mellow sm inspect <file.sm> [--json]
mellow sm unpack <in> -o <out>
```

## Runtime flags ของ `run` / `check` / `build`

ใส่ที่ตำแหน่งไหนก็ได้ และจะถูกตัดออกก่อนส่ง argument ให้สคริปต์

| Flag | ผล |
| --- | --- |
| `--seed N`, `--seed=N` | ตั้ง seed ของ `random()` |
| `--jit` | ใช้ Cranelift JIT เมื่อ build รองรับ |
| `--jit-strict` | ใช้ JIT และ fail ถ้าใช้ไม่ได้ |
| `--allow-input`, `--allow-ask` | อนุญาตให้อ่าน input จากผู้ใช้ |
| `--data-write` | เปิดให้ data layer เขียนไฟล์/SQLite |
| `--data-max-rows N` | จำกัดจำนวนแถวต่อ query |
| `--allow-net` | เปิด network ทั้งหมด |
| `--allow-ffi` | เปิด dynamic C ABI FFI (`ffi.load`/`ffi.bind`, หรือตั้ง `MELLOW_ALLOW_FFI=1`) |
| `--net-http-allow <prefix>` | จำกัด HTTP ปลายทางตาม origin/path boundary |
| `--net-ws-allow <prefix>` | จำกัด WebSocket ปลายทาง |
| `--net-max-bytes N` | จำกัดขนาด response |
| `--net-timeout <sec>` | timeout ของ network |

## คำสั่งที่ถูกถอดออกใน 3.1.0

`mellow fmt`, `mellow modules`, `mellow lsp`, `mellow init`, `mellow native`,
`mellow record` / `mellow replay`, `mellow test` และ `mellow playground`
เป็นของ Python tooling layer เดิมซึ่งถูกลบไปพร้อม `src/mellowlang/`
ใช้ `mellow check` แทน `mellow fmt`/`mellow test` ใน CI
