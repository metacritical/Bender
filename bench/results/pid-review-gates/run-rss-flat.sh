#!/bin/sh
# run-rss-flat.sh <label> <bender-binary> -- one rss-flat.ben row per n.
# Prints: <label> n=<n> load1=<load> max_rss_bytes=<bytes> <script stderr>
# Run from the repository root with BENDER_* / JANET_* cleared.
label=$1
bin=$2
dir=$(dirname "$0")
for n in 100000 200000 400000; do
  load=$(uptime | sed 's/.*load averages*: *//; s/[, ].*//')
  out=$( { /usr/bin/time -l "$bin" "$dir/rss-flat.ben" "$n" ; } 2>&1 )
  rss=$(printf '%s\n' "$out" | awk '/maximum resident set size/ {print $1}')
  line=$(printf '%s\n' "$out" | grep '^n=')
  echo "$label n=$n load1=$load max_rss_bytes=$rss $line"
done
