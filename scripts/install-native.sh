#!/usr/bin/env sh
# Compatibility wrapper for the pre-3.1.0 installer.
#
# The real installer is ./install.sh at the repository root: it copies a
# prebuilt bin/mellow or builds one with scripts/build-native.sh (a C compiler
# is enough — CMake is no longer required). This wrapper keeps the old
# `scripts/install-native.sh --prefix ... --uninstall` invocations working.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ARGS=""

while [ "$#" -gt 0 ]; do
  case "$1" in
    --prefix)
      ARGS="$ARGS --prefix $2"
      shift 2
      ;;
    --no-build|--add-path)
      shift
      ;;
    --uninstall)
      ARGS="$ARGS --uninstall"
      shift
      ;;
    -h|--help)
      echo "Usage: scripts/install-native.sh [--prefix DIR] [--add-path] [--uninstall]"
      echo "This is a wrapper around ./install.sh."
      exit 0
      ;;
    *)
      echo "unknown option: $1" >&2
      exit 2
      ;;
  esac
done

# shellcheck disable=SC2086
exec "$ROOT/install.sh" $ARGS
