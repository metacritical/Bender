#!/bin/sh
# AI-authored release packager. Invoke from a fresh checkout of the release.
set -eu

[ "$#" -ge 1 ] && [ "$#" -le 2 ] || {
    echo "Usage: sh scripts/package-macos.sh OUTPUT_DIR [SOURCE_DIR]" >&2; exit 1;
}
[ "$(uname -s)" = Darwin ] || { echo "Packaging requires macOS." >&2; exit 1; }
case "$(uname -m)" in
    arm64|x86_64) arch=$(uname -m) ;;
    *) echo "Unsupported Mac architecture." >&2; exit 1 ;;
esac

mkdir -p "$1"
output=$(cd "$1" && pwd -P)
repo=$(cd "${2:-$(dirname "$0")/..}" && pwd -P)
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-macos-package.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
trap 'exit 1' HUP INT TERM
export BENDER_NO_PROFILE=1
jobs=$(sysctl -n hw.ncpu)
[ "$jobs" -le 6 ] || jobs=6
make -C "$repo" -j"$jobs" NATIVE_EXECUTORS=1 install PREFIX=/usr/local DESTDIR="$root/stage" LDCONFIG= </dev/null
installed="$root/stage/usr/local"
version=$("$installed/bin/bender" -e '(print bender/version)')
case "$version" in
    ''|*[!0-9a-z.-]*) echo "Invalid release version: $version." >&2; exit 1 ;;
esac
printf '%s\n' "$version" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+(-(alpha|beta|rc)\.[0-9]+)?$' || exit 1
if [ -n "${BENDER_RELEASE_TAG:-}" ] && [ "$BENDER_RELEASE_TAG" != "v$version" ]; then
    printf 'Tag %s does not match compiler version %s\n' "$BENDER_RELEASE_TAG" "$version" >&2
    exit 1
fi

# Isolate the executable's package paths from system installs and the build
# prefix. The launcher and the real binary must remain beside each other.
mv "$installed/bin/bender" "$installed/bin/bender-real"
cat > "$installed/bin/bender" <<'EOF'
#!/bin/sh
set -eu
bin=$(CDPATH= cd -- "$(dirname "$0")" && pwd -P)
: "${BENDER_PATH:=$bin/../lib/bender}"
: "${BENDER_TOOLS:=$bin/../lib/bender/tools}"
export BENDER_PATH BENDER_TOOLS
exec "$bin/bender-real" "$@"
EOF
chmod 755 "$installed/bin/bender"
sed -e 's|^prefix=.*|prefix=${pcfiledir}/../..|' \
    -e 's|^includedir=.*|includedir=${prefix}/include/bender|' \
    -e 's|^libdir=.*|libdir=${prefix}/lib|' \
    "$installed/lib/pkgconfig/bender.pc" > "$root/bender.pc"
mv "$root/bender.pc" "$installed/lib/pkgconfig/bender.pc"
cp "$repo/LICENSE" "$repo/LICENSE-Orion" "$installed/"

name="bender-v$version-macos-$arch"
mv "$installed" "$root/$name"
tar -czf "$root/$name.tar.gz" -C "$root" "$name"

# Test the actual archive after relocating it, outside the checkout.
mkdir "$root/unpacked" "$root/smoke"
tar -xzf "$root/$name.tar.gz" -C "$root/unpacked"
bin="$root/unpacked/$name/bin"
lipo "$bin/bender-real" -verify_arch "$arch"
cd "$root/smoke"
unset BENDER_TOOLS BENDER_PATH
cp "$repo/test/fixtures/aot-clj/spec-namespaces.ben" smoke.ben
test "$("$bin/bender" smoke.ben)" = "spec namespace: ok"
"$bin/bender" --aot smoke.ben --native --no-auto-pgo -o smoke </dev/null
test "$(./smoke)" = "spec namespace: ok"

cp "$root/$name.tar.gz" "$output/"
(cd "$output" && shasum -a 256 "$name.tar.gz" > "$name.tar.gz.sha256")
printf 'Qualified macOS package: %s/%s.tar.gz\n' "$output" "$name"
