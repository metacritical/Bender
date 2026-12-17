#!/bin/sh
# AI-authored PDF generator. Run from any directory with Pandoc and WeasyPrint.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${1:-"$here/docs/bender-cheatsheet.pdf"}
case "$out" in /*) ;; *) out="$(pwd)/$out" ;; esac
scratch=$(mktemp -d "${TMPDIR:-/tmp}/bender-cheatsheet-XXXXXXXX")
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

pandoc --from=gfm --to=html5 --standalone --section-divs --syntax-highlighting=none \
    --embed-resources --metadata='pagetitle:Bender cheat sheet' \
    --css="$here/docs/compiler/cheatsheet.css" "$here/docs/bender-cheatsheet.md" \
    -o "$scratch/cheatsheet.html"
weasyprint "$scratch/cheatsheet.html" "$scratch/cheatsheet.pdf"
test -s "$scratch/cheatsheet.pdf"
cp "$scratch/cheatsheet.pdf" "$out"
