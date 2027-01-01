#!/bin/sh
# Check runner argument boundaries, CRLF output and equally broken runs
# before comparing the real binaries. AI-authored by OpenAI GPT-6.3 Astra.
set -eu
root=$(mktemp -d "${TMPDIR:-/tmp}/record-runner.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
export TMPDIR="$root"
cat > "$root/runner" <<'EOF'
set -eu
test "$#" = 4
test "$1" = "loader prefix"
test "$4" = "test/record-fast-transcript.ben"
case "$2" in
    missing) echo "truncated"; exit 0 ;;
    mismatch) echo "$3" ;;
esac
printf 'transcript done\r\n'
case "$2:$3" in
    failed:*|late:slow) exit 1 ;;
esac
EOF
compare() {
    sh test/record-fast-differential.sh fast slow sh "$root/runner" "loader prefix" "$1" > "$root/log" 2>&1
}
compare normal || { cat "$root/log" >&2; exit 1; }
for mode in failed late missing mismatch; do
    if compare "$mode"; then
        echo "record comparison accepted $mode" >&2
        exit 1
    fi
done
