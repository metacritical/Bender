#!/bin/sh
# AI-authored PDF generator. Needs build/bender (or BENDER), Pandoc and WeasyPrint.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${1:-"$here/docs/bender-cheatsheet.pdf"}
case "$out" in /*) ;; *) out="$(pwd)/$out" ;; esac
scratch=$(mktemp -d "${TMPDIR:-/tmp}/bender-cheatsheet-XXXXXXXX")
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

BENDER_CHEATSHEET_BIN=${BENDER:-"$here/build/bender"}
BENDER_CHEATSHEET_HIGHLIGHTER="$here/tools/cheatsheet-highlight.ben"
BENDER_NO_PROFILE=1
export BENDER_CHEATSHEET_BIN BENDER_CHEATSHEET_HIGHLIGHTER BENDER_NO_PROFILE
"$BENDER_CHEATSHEET_BIN" --no-jit "$BENDER_CHEATSHEET_HIGHLIGHTER" --css > "$scratch/syntax.css" </dev/null
pandoc --from=gfm --to=html5 --standalone --section-divs \
    --embed-resources --metadata='pagetitle:Bender cheat sheet' \
    --lua-filter="$here/tools/cheatsheet-highlight.lua" \
    --css="$here/docs/compiler/cheatsheet.css" --css="$scratch/syntax.css" \
    "$here/docs/bender-cheatsheet.md" \
    -o "$scratch/cheatsheet.html"
weasyprint "$scratch/cheatsheet.html" "$scratch/cheatsheet.pdf"
test -s "$scratch/cheatsheet.pdf"
cp "$scratch/cheatsheet.pdf" "$out"
