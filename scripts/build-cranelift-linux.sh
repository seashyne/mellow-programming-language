#!/usr/bin/env bash
set -euo pipefail

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
PREFIX="${PREFIX:-$HOME/.local}"
BIN_DIR="$PREFIX/bin"
SHARE_DIR="$PREFIX/share/mellow"
STUB_DIR="$SHARE_DIR/stubs"

echo "==> Building Cranelift staticlib (release)..."
cargo build --release --manifest-path "$ROOT/native/cranelift/Cargo.toml"
CRANELIFT_LIB="$ROOT/native/cranelift/target/release/libmellow_cranelift.a"

TMPDIR="$(mktemp -d)"
trap 'rm -rf "$TMPDIR"' EXIT

CFLAGS="-std=c99 -O2 -fPIC -DMELLOW_ARCH_X86_64=1 -DMELLOW_HAVE_CRANELIFT=1 \
  -I$ROOT/native/standalone/include -I$ROOT/native/sm/include -I$ROOT/native/standalone/vendor/sqlite"

CORE_SRCS=(
  "$ROOT/native/standalone/src/mellowrt_core.c"
  "$ROOT/native/standalone/src/mellowrt_debug.c"
  "$ROOT/native/standalone/src/mellowrt_ledger.c"
  "$ROOT/native/standalone/src/mellowrt_money.c"
  "$ROOT/native/standalone/src/mellowrt_platform.c"
  "$ROOT/native/standalone/src/mellowrt_packages.c"
  "$ROOT/native/standalone/src/mellowrt_pkg.c"
  "$ROOT/native/standalone/src/mellowrt_scheduler.c"
  "$ROOT/native/standalone/src/mellowrt_save.c"
  "$ROOT/native/standalone/src/mellowrt_server.c"
  "$ROOT/native/standalone/src/mellowrt_sm_cli.c"
  "$ROOT/native/standalone/src/mellowrt_storage.c"
  "$ROOT/native/standalone/src/mellowrt_syscalls.c"
  "$ROOT/native/standalone/src/mellow_runtime.c"
  "$ROOT/native/standalone/src/mellow_aot.c"
  "$ROOT/native/standalone/src/mellow_export.c"
  "$ROOT/native/standalone/src/mellow_update.c"
  "$ROOT/native/standalone/src/mellow_cl_rt.c"
  "$ROOT/native/standalone/src/mellowc.c"
  "$ROOT/native/standalone/src/mellowc_lexer.c"
  "$ROOT/native/standalone/src/mellowc_modules.c"
  "$ROOT/native/standalone/src/mellowc_parser.c"
  "$ROOT/native/sm/src/sm_native.c"
  "$ROOT/native/standalone/vendor/sqlite/sqlite3.c"
)

echo "==> Compiling C runtime objects..."
for src in "${CORE_SRCS[@]}"; do
  obj="$TMPDIR/$(basename "$src" .c).o"
  gcc $CFLAGS -Wno-format-truncation -c "$src" -o "$obj"
done

ar rcs "$TMPDIR/libmellowrt_core.a" "$TMPDIR"/*.o

mkdir -p "$BIN_DIR" "$STUB_DIR" "$ROOT/bin" "$ROOT/share/mellow"

echo "==> Linking mellow with Cranelift JIT + AOT..."
gcc $CFLAGS "$ROOT/native/standalone/src/mellowrt_main.c" \
  -Wl,--start-group "$TMPDIR/libmellowrt_core.a" "$CRANELIFT_LIB" -Wl,--end-group \
  -lm -lpthread -ldl -o "$BIN_DIR/mellow"

cp "$BIN_DIR/mellow" "$BIN_DIR/mellowrt"
cp "$BIN_DIR/mellow" "$ROOT/bin/mellow"

echo "==> Linking Linux ELF stub runner..."
gcc $CFLAGS "$ROOT/native/standalone/stubs/stub_runner.c" \
  -Wl,--start-group "$TMPDIR/libmellowrt_core.a" "$CRANELIFT_LIB" -Wl,--end-group \
  -lm -lpthread -ldl -o "$STUB_DIR/stub_x86_64"

cp "$STUB_DIR/stub_x86_64" "$BIN_DIR/mellow-stub-runner"
cp "$STUB_DIR/stub_x86_64" "$ROOT/bin/stub_runner"

echo "==> Installing mellow_cl_rt.o for zero-cc Cranelift AOT linking..."
cp "$TMPDIR/mellow_cl_rt.o" "$SHARE_DIR/mellow_cl_rt.o"
cp "$TMPDIR/mellow_cl_rt.o" "$ROOT/share/mellow/mellow_cl_rt.o"

chmod +x "$BIN_DIR/mellow" "$BIN_DIR/mellowrt" "$BIN_DIR/mellow-stub-runner" "$STUB_DIR/stub_x86_64"

echo "==> Done! Verifying installation:"
"$BIN_DIR/mellow" doctor
