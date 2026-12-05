#!/bin/sh
# AI-authored: compare the actual generated shift executors with the
# interpreter. Every shift opcode (sl sr sru slim srim sruim) is lowered
# natively with the VM's masked semantics: in-domain operands must never exit
# at a shift (one native entry and one return exit per call, work profile and
# per-opcode exit counts), while out-of-domain operands (overloads, missing
# methods, abstract integers, range/integrality errors) must exit to the VM
# at the shift. Output must match the interpreter byte for byte in each mode.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-shifts-XXXXXXXX")
export BENDER_NO_PROFILE=1
fixture=test/fixtures/native-shift-boundary.ben
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$fixture" --native --native-telemetry --no-auto-pgo -o "$root/image" > "$root/build.log" 2>&1
generated="$root/image-native"
names="left right unsigned"
for n in m128 m33 m1 0 1 31 32 33 63 64 127; do names="$names sl-$n sr-$n sru-$n"; done
for name in $names; do
  grep -q "^[0-9][0-9]* $name\$" "$generated/native-executors.txt"
done
test "$(wc -l < "$generated/native-executors.txt")" -eq 36
# Each descriptor carries the masked-shift contract (2) and no shift is left
# as a VM boundary in the generated C.
test "$(grep -c '_code = {.*,2,NULL};$' "$generated/native.c")" -eq 36
# (`! cmd` never trips set -e, so negative checks fail explicitly.)
if grep -q 'VM owns shift' "$generated/native.c"; then echo 'shift boundary emitted' >&2; exit 1; fi
grep -q 'nx_shl32((int32_t)' "$generated/native.c"
grep -q 'nx_shr32((int32_t)' "$generated/native.c"
grep -q 'nx_ushr32((uint32_t)' "$generated/native.c"
for mode in all domain edge; do
  ./build/bender "$fixture" "$mode" > "$root/vm-$mode.out"
  "$root/image" --work-profile "$root/profile-$mode.json" "$mode" > "$root/native-$mode.out" 2> "$root/native-$mode.err"
  if grep -q 'registration refused' "$root/native-$mode.err"; then cat "$root/native-$mode.err" >&2; exit 1; fi
  cmp "$root/vm-$mode.out" "$root/native-$mode.out"
done
python3 - "$root" src/include/bender.h <<'EOF'
import json, re, sys
root, header = sys.argv[1], sys.argv[2]
text = re.sub(r"/\*.*?\*/", "", open(header).read(), flags=re.DOTALL)
body = re.search(r"enum BenderOpCode \{(.*?)\};", text, re.DOTALL).group(1)
opcode = {name.strip(): i for i, name in enumerate(body.split(",")) if name.strip()}
shifts = ["JOP_SHIFT_LEFT", "JOP_SHIFT_LEFT_IMMEDIATE", "JOP_SHIFT_RIGHT",
          "JOP_SHIFT_RIGHT_IMMEDIATE", "JOP_SHIFT_RIGHT_UNSIGNED",
          "JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE"]
def run(mode):
    work = json.load(open(f"{root}/profile-{mode}.json"))
    exits = {}
    for line in open(f"{root}/native-{mode}.err"):
        m = re.fullmatch(r"exit-opcode (\d+) (\d+)\n", line)
        if m: exits[int(m.group(1))] = int(m.group(2))
    calls = int(re.search(r"^shift calls (\d+)$", open(f"{root}/native-{mode}.out").read(), re.M).group(1))
    return work, exits, calls
work, exits, calls = run("domain")
d = work["deterministic"]
# Native entry at PC 0 runs the whole loop; the only VM exit is the return.
assert calls > 1000, calls
assert d["native_entries"] == calls, (d["native_entries"], calls)
assert d["native_boundary_exits"] == calls, (d["native_boundary_exits"], calls)
assert d["vm_exits"] == calls, (d["vm_exits"], calls)
assert d["native_ops"] > 6 * calls, (d["native_ops"], calls)
assert exits.get(opcode["JOP_RETURN"]) == calls, (exits, calls)
assert all(exits.get(opcode[s], 0) == 0 for s in shifts), exits
rows = work["top_native_ops"] + work["top_vm_exits"]
assert rows and all(r["entries"] == r["vm_exits"] > 0 for r in rows), rows
domain_calls = calls
work, exits, calls = run("edge")
d = work["deterministic"]
assert all(exits.get(opcode[s], 0) > 0 for s in shifts), exits
assert d["native_entries"] > 0 and d["vm_exits"] > d["native_boundary_exits"], d
print("native shift exits: domain 0 in", domain_calls, "calls; edge", calls, "calls",
      {s[4:].lower(): exits[opcode[s]] for s in shifts})
EOF
echo 'native shift lowering parity passed'
