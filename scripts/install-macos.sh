#!/bin/sh
# AI-authored source installer. Run from a Bender Git checkout.
set -eu

die() { printf '%s\n' "$*" >&2; exit 1; }

[ "$#" -le 1 ] || die "Usage: sh scripts/install-macos.sh [absolute-prefix]"
[ "$(uname -s)" = Darwin ] || die "This installer is for macOS. See docs/building.md."
[ "$(id -u)" -ne 0 ] || die "Run this installer without sudo."
xcode-select -p >/dev/null 2>&1 || die "Install the Apple command-line tools with: xcode-select --install"

prefix=${1:-"$HOME/.local"}
case "$prefix" in
    /*) ;;
    *) die "The install prefix must be an absolute path." ;;
esac
case "$prefix" in
    *[!a-zA-Z0-9/_.-]*) die "Use a prefix without spaces or shell punctuation." ;;
esac

repo=$(git -C "$(dirname "$0")/.." rev-parse --show-toplevel)
commit=$(git -C "$repo" rev-parse --verify HEAD)
build_id=$(git -C "$repo" rev-parse --short "$commit")
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-macos.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
trap 'exit 1' HUP INT TERM

# Archive the committed revision so untracked files and builds configured
# with a different prefix cannot leak into this install.
git -C "$repo" archive --output "$root/source.tar" "$commit"
mkdir "$root/src"
tar -xf "$root/source.tar" -C "$root/src"
mkdir -p "$prefix"
[ -w "$prefix" ] || die "Cannot write to $prefix. Choose a user-owned prefix."
jobs=$(sysctl -n hw.ncpu)
[ "$jobs" -le 6 ] || jobs=6

(
    cd "$root/src"
    BENDER_NO_PROFILE=1 make -j"$jobs" install "PREFIX=$prefix" "BENDER_BUILD=\"\\\"$build_id\\\"\"" \
        NATIVE_EXECUTORS=1 LDCONFIG= DESTDIR= </dev/null
)
cd "$root"
"$prefix/bin/bender" --version
printf 'Installed %s/bin/bender\n' "$prefix"
printf 'If needed, add this directory to PATH: %s/bin\n' "$prefix"
