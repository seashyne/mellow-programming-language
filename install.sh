#!/usr/bin/env bash
# ============================================================
#  MellowLang v3.1.0 — Linux / macOS installer (native only)
#
#  The CLI is a self-contained C binary. No Python, no pip, no
#  virtualenv: the installer copies (or builds) `mellow` and puts
#  it on your PATH.
#
#  Usage:
#    chmod +x install.sh && ./install.sh
#    ./install.sh --prefix /opt/mellow   # custom install dir
#    ./install.sh --build                # always compile from source
#    ./install.sh --uninstall            # remove the installed binary
# ============================================================
set -euo pipefail

VERSION="3.1.0"
APPNAME="MellowLang"
DEFAULT_PREFIX="$HOME/.local"
INSTALL_PREFIX="$DEFAULT_PREFIX"
FORCE_BUILD=0
UNINSTALL=0

RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'; CYAN='\033[0;36m'; BOLD='\033[1m'; RESET='\033[0m'
info()  { echo -e "${CYAN}[INFO]${RESET}  $*"; }
ok()    { echo -e "${GREEN}[OK]${RESET}    $*"; }
warn()  { echo -e "${YELLOW}[WARN]${RESET}  $*"; }
error() { echo -e "${RED}[ERROR]${RESET} $*" >&2; }
die()   { error "$*"; exit 1; }

while [[ $# -gt 0 ]]; do
  case "$1" in
    --prefix)    INSTALL_PREFIX="$2"; shift 2 ;;
    --prefix=*)  INSTALL_PREFIX="${1#*=}"; shift ;;
    --build)     FORCE_BUILD=1; shift ;;
    --uninstall) UNINSTALL=1; shift ;;
    -h|--help)
      echo "Usage: $0 [--prefix DIR] [--build] [--uninstall]"
      exit 0 ;;
    *) die "Unknown argument: $1" ;;
  esac
done

OS="linux"
[[ "$(uname -s)" == "Darwin" ]] && OS="macos"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR"
BIN_DIR="$INSTALL_PREFIX/bin"

echo -e "${BOLD}"
echo "  ╔══════════════════════════════════════╗"
echo "  ║  $APPNAME v$VERSION Installer         ║"
echo "  ║  Platform: $OS (native C)            "
echo "  ╚══════════════════════════════════════╝"
echo -e "${RESET}"

if [[ $UNINSTALL -eq 1 ]]; then
  info "Uninstalling $APPNAME..."
  rm -f "$BIN_DIR/mellow" "$BIN_DIR/mellowrt"
  rm -f "$HOME/.local/bin/mellow" "/usr/local/bin/mellow"
  ok "$APPNAME removed from $BIN_DIR"
  exit 0
fi

# ── pick a binary: prebuilt, or build from source ───────────
PREBUILT="$ROOT/bin/mellow"
BUILD_OUT="$ROOT/build/native/mellow"
SOURCE_BIN=""

if [[ $FORCE_BUILD -eq 0 && -x "$PREBUILT" ]]; then
  SOURCE_BIN="$PREBUILT"
  info "Using prebuilt binary: $PREBUILT"
fi

if [[ -z "$SOURCE_BIN" ]]; then
  [[ -f "$ROOT/scripts/build-native.sh" ]] || die "scripts/build-native.sh not found in $ROOT"
  info "Building the native CLI from source..."
  "$ROOT/scripts/build-native.sh" --release --out "$BUILD_OUT" >/dev/null || die "build failed"
  SOURCE_BIN="$BUILD_OUT"
  ok "Built $BUILD_OUT"
fi

[[ -x "$SOURCE_BIN" ]] || die "no usable mellow binary at $SOURCE_BIN"

# ── install ─────────────────────────────────────────────────
mkdir -p "$BIN_DIR"
install -m 755 "$SOURCE_BIN" "$BIN_DIR/mellow"
ok "Installed $BIN_DIR/mellow"

# ── PATH check ──────────────────────────────────────────────
case "${SHELL:-}" in
  */zsh)  SHELL_RC="$HOME/.zshrc" ;;
  */fish) SHELL_RC="$HOME/.config/fish/config.fish" ;;
  *)      SHELL_RC="$HOME/.bashrc" ;;
esac

if [[ ":$PATH:" != *":$BIN_DIR:"* ]]; then
  warn "$BIN_DIR is not in PATH."
  echo ""
  if [[ "$SHELL" == */fish ]]; then
    echo "  Add it with:  fish_add_path $BIN_DIR"
  else
    echo "  Add this line to $SHELL_RC:"
    echo "    export PATH=\"$BIN_DIR:\$PATH\""
  fi
  echo ""
  if [[ -t 0 ]]; then
    read -rp "  Add it to $SHELL_RC automatically? [y/N] " _ans
    if [[ "$_ans" =~ ^[Yy]$ ]]; then
      printf '\n# %s %s\n' "$APPNAME" "$VERSION" >> "$SHELL_RC"
      if [[ "$SHELL" == */fish ]]; then
        echo "fish_add_path $BIN_DIR" >> "$SHELL_RC"
      else
        echo "export PATH=\"$BIN_DIR:\$PATH\"" >> "$SHELL_RC"
      fi
      ok "PATH updated in $SHELL_RC"
    fi
  fi
fi

# ── verify ──────────────────────────────────────────────────
echo ""
echo -e "${BOLD}Verifying installation...${RESET}"
"$BIN_DIR/mellow" --version || die "installed binary did not run"
echo ""
"$BIN_DIR/mellow" doctor || true

echo ""
echo -e "${BOLD}${GREEN}══════════════════════════════════════════${RESET}"
echo -e "${BOLD}  $APPNAME v$VERSION installed!${RESET}"
echo -e "${BOLD}${GREEN}══════════════════════════════════════════${RESET}"
echo ""
echo "  Quick start:"
echo "    mellow run examples/hello.mellow"
echo "    mellow build examples/hello.mellow -o hello"
echo "    mellow --help"
echo ""
echo "  Docs: docs/  |  Examples: examples/"
echo ""
