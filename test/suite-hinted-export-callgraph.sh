#!/bin/sh
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
scratch=$(mktemp -d "$BENDER_AOT_TEST_ROOT/bender-hinted-callgraph-XXXXXXXX")
fixture=test/fixtures/hinted-export
export BENDER_NO_PROFILE=1
./build/bender tools/callgraph.ben "$fixture/caller.ben" > "$scratch/caller" 2>&1
grep -Eq '^def [0-9]+ hot ' "$scratch/caller"
# cold is neither hinted nor profiled: it must stay absent. The hinted private
# secret is retained on purpose (06e359818: private hints are checked
# contracts), so it must be present and carry its hint.
if grep -Eq '^def [0-9]+ cold ' "$scratch/caller"; then echo "$scratch/caller: unexpected match" >&2; exit 1; fi
secret=$(awk '$1 == "def" && $3 == "secret" {print $2}' "$scratch/caller")
[ -n "$secret" ]
grep -q "^hint $secret long -> long$" "$scratch/caller"
hot=$(awk '$1 == "def" && $3 == "hot" {print $2}' "$scratch/caller")
inv=$(awk '$1 == "def" && $3 == "invoke" {print $2}' "$scratch/caller")
grep -q "^hint $hot " "$scratch/caller"
# the fixture routes through an invoke wrapper: hot must have exactly one
# resolved in-edge, and it must be the wrapper's direct call -- the
# imported function is never re-registered as a closure `contains` edge
[ "$(awk -v h="$hot" '$1 == "calls" && $3 == h' "$scratch/caller" | wc -l)" -eq 1 ]
grep -q "^calls $inv $hot$" "$scratch/caller"
if grep -q "^contains $inv $hot$" "$scratch/caller"; then echo "$scratch/caller: unexpected match" >&2; exit 1; fi
./build/bender tools/callgraph.ben "$fixture/prefix.ben" > "$scratch/prefix" 2>&1
hot=$(awk '$1 == "def" && $3 == "hot" {print $2}' "$scratch/prefix")
inv=$(awk '$1 == "def" && $3 == "invoke" {print $2}' "$scratch/prefix")
grep -q "^calls $inv $hot$" "$scratch/prefix"
[ "$(awk -v h="$hot" '$1 == "calls" && $3 == h' "$scratch/prefix" | wc -l)" -eq 1 ]
./build/bender tools/callgraph.ben "$fixture/direct.ben" > "$scratch/direct" 2>&1
grep -q '^def 1 direct ' "$scratch/direct"
grep -q '^hint 1 long -> long$' "$scratch/direct"
if grep -q '^contains 0 1$' "$scratch/direct"; then echo "$scratch/direct: unexpected match" >&2; exit 1; fi

./build/bender tools/callgraph.ben "$fixture/duplicate.ben" > "$scratch/duplicate" 2>&1
first=$(awk '$1 == "def" && $3 == "hot" {print $2; exit}' "$scratch/duplicate")
inv=$(awk '$1 == "def" && $3 == "invoke" {print $2}' "$scratch/duplicate")
# the call resolves to the first registered hot; it never fans out to the
# later same-named registration (nor to any third id)
grep -q "^calls $inv $first$" "$scratch/duplicate"
[ "$(awk -v i="$inv" '$1 == "calls" && $2 == i' "$scratch/duplicate" | wc -l)" -eq 1 ]
./build/bender tools/callgraph.ben "$fixture/alias-collision.ben" > "$scratch/alias" 2>&1
inv=$(awk '$1 == "def" && $3 == "invoke" {print $2}' "$scratch/alias")
grep -q "^ambiguous $inv hot$" "$scratch/alias"
if grep -Eq "^calls $inv [0-9]+$" "$scratch/alias"; then echo "$scratch/alias: unexpected match" >&2; exit 1; fi
./build/bender tools/callgraph.ben "$fixture/malformed.ben" > "$scratch/malformed" 2>&1
grep -q 'malformed hinted export:.*broken' "$scratch/malformed"
if grep -Eq '^hint [0-9]+ ' "$scratch/malformed"; then echo "$scratch/malformed: unexpected match" >&2; exit 1; fi
./build/bender tools/callgraph.ben "$fixture/name-collision.ben" > "$scratch/collision" 2>&1
grep -q 'analysis retention refused for hinted def hot' "$scratch/collision"
grep -q 'hinted export not registered unambiguously:.*hot' "$scratch/collision"
if grep -Eq '^hint [0-9]+ ' "$scratch/collision"; then echo "$scratch/collision: unexpected match" >&2; exit 1; fi

./build/bender tools/callgraph.ben "$fixture/profile-caller.ben" \
  "$fixture/profile-duplicate.ben" --profile "$fixture/profile-positive.jdn" > "$scratch/profile" 2>&1
# profile-duplicate.ben defines a second, zero-call hot: the
# positive-call retention rule keeps it out (no second def), and the
# caller's import edge must resolve to the one retained hot
hot=$(awk '$1 == "def" && $3 == "hot" {print $2}' "$scratch/profile")
inv=$(awk '$1 == "def" && $3 == "invoke" {print $2}' "$scratch/profile")
[ -n "$hot" ] && [ -n "$inv" ]
[ "$(awk '$1 == "def" && $3 == "hot"' "$scratch/profile" | wc -l)" -eq 1 ]
# cold has zero profile calls: absent. The unhinted private secret appears only
# through callgraph-units.ben register-real-import-functions, which registers
# private module functions of an imported module regardless of `only` (7d1e45abf)
# for executor attachment; profile selection itself skips private defs
# (specials_def.c), so it carries no hint row.
if grep -Eq '^def [0-9]+ cold ' "$scratch/profile"; then echo "$scratch/profile: unexpected match" >&2; exit 1; fi
secret=$(awk '$1 == "def" && $3 == "secret" {print $2}' "$scratch/profile")
if [ -n "$secret" ] && grep -q "^hint $secret " "$scratch/profile"; then echo "$scratch/profile: unexpected hint on private secret" >&2; exit 1; fi
[ "$(awk -v h="$hot" '$1 == "calls" && $3 == h' "$scratch/profile" | wc -l)" -eq 1 ]
grep -q "^calls $inv $hot$" "$scratch/profile"
if grep -q "^contains $inv $hot$" "$scratch/profile"; then echo "$scratch/profile: unexpected match" >&2; exit 1; fi
./build/bender tools/callgraph.ben "$fixture/profile-module.ben" \
  --profile "$fixture/profile-merged.jdn" > "$scratch/profile-merged" 2>&1
grep -q '^def 1 hot ' "$scratch/profile-merged"
grep -q '^profile-seed hot 0 number home,worker$' "$scratch/profile-merged"
./build/bender tools/callgraph.ben "$fixture/profile-module.ben" \
  --profile "$fixture/profile-merged-conflict.jdn" > "$scratch/profile-merged-conflict" 2>&1
grep -q '^def 1 hot ' "$scratch/profile-merged-conflict"
grep -q '^profile-conflict hot 0 number:home string:worker$' "$scratch/profile-merged-conflict"
./build/bender tools/callgraph.ben "$fixture/profile-module.ben" \
  --profile "$fixture/profile-ambiguous.jdn" > "$scratch/profile-ambiguous" 2>&1
grep -q 'profile retention refused for .*hot: duplicate identity or definition' "$scratch/profile-ambiguous"
if grep -q '^def 1 hot ' "$scratch/profile-ambiguous"; then echo "$scratch/profile-ambiguous: unexpected match" >&2; exit 1; fi
./build/bender tools/callgraph.ben "$fixture/profile-module.ben" \
  --profile "$fixture/profile-wrong-line.jdn" > "$scratch/profile-wrong-line" 2>&1
grep -q 'profiled def hot: source line does not match child identity' "$scratch/profile-wrong-line"
if grep -q '^def 1 hot ' "$scratch/profile-wrong-line"; then echo "$scratch/profile-wrong-line: unexpected match" >&2; exit 1; fi
./build/bender tools/callgraph.ben "$fixture/profile-same-name.ben" \
  --profile "$fixture/profile-same-name.jdn" > "$scratch/profile-same-name" 2>&1
grep -q 'profile retention refused for .*hot: duplicate identity or definition' "$scratch/profile-same-name"
if grep -Eq '^def [0-9]+ hot ' "$scratch/profile-same-name"; then echo "$scratch/profile-same-name: unexpected match" >&2; exit 1; fi
printf 'hinted callgraph: qualified resolution, collision refusal, orphan edges, malformed warning OK (%s)\n' "$scratch"
