#!/usr/bin/env sh
# Build the standalone native CLI without CMake.
#
# The CMake project is the canonical build, but release machines and minimal
# containers often have a C compiler and nothing else.  This script mirrors
# native/standalone/CMakeLists.txt (same sources, same include paths) so a
# single `cc` invocation is enough.
#
# Usage:
#   scripts/build-native.sh                 # -> build/native/mellow
#   scripts/build-native.sh --out /tmp/m   # custom output path
#   scripts/build-native.sh --sanitize      # ASan + UBSan debug build
#   scripts/build-native.sh --release       # -O2 (default)
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
NATIVE="$ROOT/native/standalone"
OUT="$ROOT/build/native/mellow"
MODE="release"
SANITIZE=0

while [ "$#" -gt 0 ]; do
  case "$1" in
    --out) OUT="$2"; shift 2 ;;
    --out=*) OUT="${1#*=}"; shift ;;
    --release) MODE="release"; shift ;;
    --debug) MODE="debug"; shift ;;
    --sanitize) SANITIZE=1; shift ;;
    -h|--help)
      sed -n '2,12p' "$0"
      exit 0
      ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
done

CC_BIN="${CC:-}"
if [ -z "$CC_BIN" ]; then
  for candidate in cc gcc clang; do
    if command -v "$candidate" >/dev/null 2>&1; then CC_BIN="$candidate"; break; fi
  done
fi
[ -n "$CC_BIN" ] || { echo "error: no C compiler found (tried cc, gcc, clang)" >&2; exit 1; }

SOURCES="
$NATIVE/src/mellowrt_core.c
$NATIVE/src/mellowrt_debug.c
$NATIVE/src/mellowrt_ledger.c
$NATIVE/src/mellowrt_money.c
$NATIVE/src/mellowrt_platform.c
$NATIVE/src/mellowrt_packages.c
$NATIVE/src/mellowrt_pkg.c
$NATIVE/src/mellowrt_scheduler.c
$NATIVE/src/mellowrt_server.c
$NATIVE/src/mellowrt_sm_cli.c
$NATIVE/src/mellowrt_storage.c
$NATIVE/src/mellowrt_syscalls.c
$NATIVE/src/mellowrt_save.c
$NATIVE/src/mellow_runtime.c
$NATIVE/src/mellow_aot.c
$NATIVE/src/mellow_export.c
$NATIVE/src/mellow_update.c
$NATIVE/src/mellow_cl_rt.c
$NATIVE/src/mellowc.c
$NATIVE/src/mellowc_lexer.c
$NATIVE/src/mellowc_modules.c
$NATIVE/src/mellowc_parser.c
$ROOT/native/sm/src/sm_native.c
$NATIVE/vendor/sqlite/sqlite3.c
$NATIVE/src/mellowrt_main.c
"

CFLAGS="-std=c99 -D_GNU_SOURCE -I$NATIVE/include -I$ROOT/native/sm/include -I$NATIVE/vendor/sqlite"
LDFLAGS="-lm"
if [ "$MODE" = "debug" ]; then
  CFLAGS="$CFLAGS -g -O0"
else
  CFLAGS="$CFLAGS -O2"
fi
if [ "$SANITIZE" -eq 1 ]; then
  CFLAGS="$CFLAGS -fsanitize=address,undefined -fno-omit-frame-pointer"
  LDFLAGS="$LDFLAGS -fsanitize=address,undefined"
fi

HOST_OS="$(uname -s)"
case "$HOST_OS" in
  Darwin|Linux) LDFLAGS="$LDFLAGS -ldl -lpthread" ;;
  MINGW*|MSYS*|CYGWIN*)
    LDFLAGS="$LDFLAGS -lws2_32"
    case "$OUT" in
      *.exe) ;;
      *) OUT="$OUT.exe" ;;
    esac
    ;;
esac

# libcurl enables the HTTPS registry client on POSIX (Windows uses WinHTTP).
# CMake does the same through find_package(CURL); here we only need the headers.
if [ "$HOST_OS" != "MINGW" ] && [ "$HOST_OS" != "MSYS" ] && [ "$HOST_OS" != "CYGWIN" ]; then
  if command -v curl-config >/dev/null 2>&1; then
    CFLAGS="$CFLAGS -DMELLOW_HAVE_LIBCURL=1 $(curl-config --cflags)"
    LDFLAGS="$LDFLAGS $(curl-config --libs)"
  elif command -v pkg-config >/dev/null 2>&1 && pkg-config --exists libcurl 2>/dev/null; then
    CFLAGS="$CFLAGS -DMELLOW_HAVE_LIBCURL=1 $(pkg-config --cflags libcurl)"
    LDFLAGS="$LDFLAGS $(pkg-config --libs libcurl)"
  fi
fi

mkdir -p "$(dirname -- "$OUT")"
# shellcheck disable=SC2086
"$CC_BIN" $CFLAGS $SOURCES -o "$OUT" $LDFLAGS

echo "built $OUT ($("$OUT" --version 2>/dev/null || echo 'version check failed'))"
