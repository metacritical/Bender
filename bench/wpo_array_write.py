"""AI-authored canonical Fannkuch measurement and offline mutable-call verifier.

The binary64 result-region panel is AI-authored by OpenAI GPT-6.2 Sol Fast.
The signed full-overwrite panel is AI-authored by OpenAI GPT-6.2 Sol Fast.
The signed induction-bounds panel is AI-authored by OpenAI GPT-6.2 Sol Fast.
The signed exact FP status panel is AI-authored by OpenAI GPT-6.2 Sol Fast.
The nonallocating i32 entry panel is AI-authored by OpenAI GPT-6.2 Sol Fast.
The signed PUSH2 forwarding panel is AI-authored by OpenAI GPT-6.2 Sol Fast.
"""

import argparse
import csv
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
import time

import wpo_array_transfer as transfer
from wpo_array_length import PROBE_FLAG, check_compile, probe_command
from wpo_pair_count import record_compiler
from wpo_array_transfer import ARMS, SIZES, block_orders, run_stem, timings
from wpo_pair_report import (
    fields, hash_value, matches, original_path, positive_ms, require, same_record, unique_object,
)
from wpo_spec_layout import REGISTRATION, ROOT, TIMEOUT, sha256


SCHEMA = "array-write-fannkuch-v1"
I32_SCHEMA = "array-write-fannkuch-i32-v1"
SHARED_SCHEMA = "array-write-fannkuch-shared-i32-v1"
# Keep the original capture schemas readable. The region comparison uses
# signed helpers in both experimental arms. AI-authored by OpenAI GPT-6.3 Astra.
REGIONS = "result-regions"
REGION_SCHEMA = "array-write-fannkuch-result-regions-v1"
REGIONS_F64 = "result-regions-f64"
REGION_F64_SCHEMA = "array-write-fannkuch-result-regions-f64-v1"
REGION_ARMS = {REGIONS: "i32", REGIONS_F64: "regions"}
FULL_WRITE = "full-write"
FULL_WRITE_SCHEMA = "array-write-fannkuch-full-write-v1"
FULL_WRITE_MARKER = b"/* WPO i32 full overwrite */"
FULL_WRITE_SWITCH = "BENDER_WPO_I32_FULL_WRITE"
I32_BOUNDS = "i32-bounds"
I32_BOUNDS_SCHEMA = "array-write-fannkuch-i32-bounds-v1"
I32_BOUNDS_MARKER = b"/* WPO i32 induction bounds */"
I32_BOUNDS_SWITCH = "BENDER_WPO_I32_BOUNDS"
I32_EXACT = "i32-exact"
I32_EXACT_SCHEMA = "array-write-fannkuch-i32-exact-v1"
I32_EXACT_MARKER = b"/* WPO exact i32 FP status */"
I32_EXACT_SWITCH = "BENDER_WPO_I32_EXACT"
I32_ENTRY = "i32-entry"
I32_ENTRY_SCHEMA = "array-write-fannkuch-i32-entry-v1"
I32_ENTRY_MARKER = b"/* WPO nonallocating i32 entry */"
I32_ENTRY_SWITCH = "BENDER_WPO_I32_ENTRY"
I32_ENTRY_GATE = re.compile(rb"\bbender_native_array_write_ok\s*\(\s*f\s*,")
I32_FORWARD = "i32-forward"
I32_FORWARD_SCHEMA = "array-write-fannkuch-i32-forward-v1"
I32_FORWARD_MARKER = b"/* WPO forward signed PUSH2 */"
I32_FORWARD_SWITCH = "BENDER_WPO_I32_FORWARD"
I32_FORWARD_ROW = re.compile(rb"wpo-unboxed forward=([1-9][0-9]{0,6})\n")
FULL_WRITE_PANELS = {
    FULL_WRITE: (FULL_WRITE,), I32_BOUNDS: ("on", I32_BOUNDS), I32_EXACT: ("on", I32_EXACT),
    I32_ENTRY: ("on", I32_ENTRY), I32_FORWARD: ("on", I32_FORWARD),
}
I32_ENTRY_PANELS = {I32_ENTRY: (I32_ENTRY,), I32_FORWARD: ("on", I32_FORWARD)}
I32_EXACT_PANELS = {I32_EXACT: (I32_EXACT,), I32_ENTRY: ("on", I32_ENTRY), I32_FORWARD: ("on", I32_FORWARD)}
LOAD_PANELS = (*REGION_ARMS, *FULL_WRITE_PANELS)
WRITE_ARMS = ("on", "i32", "regions", FULL_WRITE, I32_BOUNDS, I32_EXACT, I32_ENTRY, I32_FORWARD)
REGION_MARKER = b"/* WPO typed result region */"
REGION_SWITCH = "BENDER_WPO_RESULT_REGIONS"
REGION_ROW = re.compile(rb"wpo-unboxed result=([1-9][0-9]{0,6}) recovered=(0|[1-9][0-9]{0,6})\n")
MARKER = b"/* WPO mixed SSA length write */"
I32_MARKER = b"/* WPO checked i32 array write */"
SHARED_MARKER = b"/* WPO shared array storage */"
GUARDED_LENGTH_MARKER = b"/* WPO guarded array length call */"
SWITCH = "BENDER_WPO_UNBOXED_LENGTH_WRITE"
I32_SWITCH = "BENDER_WPO_UNBOXED_LENGTH_I32"
SHARED_SWITCH = "BENDER_WPO_GLOBAL_ARRAYS"
PREREQUISITES = ("BENDER_WPO_UNBOXED_LENGTH", "BENDER_WPO_UNBOXED_LENGTH_CFG",
                 "BENDER_WPO_UNBOXED_LENGTH_LOOP")
WRITE = re.compile(rb"wpo-unboxed write=(0|[1-9][0-9]{0,6})\n")
I32_ROWS = {
    "length_hits": re.compile(rb"wpo-unboxed length=([1-9][0-9]{0,19})\n"),
    "i32_commits": re.compile(rb"wpo-unboxed i32=(0|[1-9][0-9]{0,6})\n"),
}
OTHER_PROBES = tuple(re.compile(rb"wpo-unboxed " + row + rb"\n") for row in (
    rb"boxed=[0-9]+ strip=[0-9]+", rb"linked=[0-9]+ recovered=[0-9]+",
    rb"arithmetic=[0-9]+",
))
LEGACY_LENGTH = re.compile(rb"wpo-unboxed length=[0-9]+\n")
ARM_LABELS = dict(zip(ARMS, ("native", "wpo", "wpo+write", "c")))
I32_ARMS = ("off", "on", "i32", "c")
F64_ARMS = ("off", "on", "regions", "c")
FULL_WRITE_ARMS = ("off", "on", FULL_WRITE, "c")
I32_BOUNDS_ARMS = ("off", "on", I32_BOUNDS, "c")
I32_EXACT_ARMS = ("off", "on", I32_EXACT, "c")
I32_ENTRY_ARMS = ("off", "on", I32_ENTRY, "c")
I32_FORWARD_ARMS = ("off", "on", I32_FORWARD, "c")
I32_LABELS = {**ARM_LABELS, "i32": "wpo+write+i32"}
SHARED_LABELS = {**I32_LABELS, "on": "wpo+shared", "i32": "wpo+shared+i32"}
I32_SUMMARY = {"probe_length_hits": "length_hits", "probe_i32_hits": "i32_commits"}

# Pin the shipped programs and independent stdout oracles even in a moved capture.
CANONICAL = {
    "fannkuch.ben": (transfer.source_path("native"),
                     "eb1ba508dec95f6fdba7f3db3d7460472f11a8bb22396fe5fa612189129c06ab"),
    "fannkuch.c": (transfer.source_path("c"),
                   "005f715deb1ffef9d85eedaed2dc4de45e08c27e84320ad5c97df6fdacd7dd3e"),
    "fannkuch.7.expected": (transfer.EXPECTED[0],
                            "2dc0a3cd4a547ba69389f97f3b447bd4d487fe6216c3cacd2f9bf8c908dc127f"),
    "fannkuch.10.expected": (transfer.EXPECTED[1],
                             "26f4debed9b9f8db7609e17f35756a3f72c1d85d40977a4377a1ef34ffc4d4c8"),
}


def capture_schema(i32, shared):
    if shared in FULL_WRITE_PANELS:
        require(i32, "full overwrite requires signed helpers")
        return {
            FULL_WRITE: FULL_WRITE_SCHEMA, I32_BOUNDS: I32_BOUNDS_SCHEMA,
            I32_EXACT: I32_EXACT_SCHEMA, I32_ENTRY: I32_ENTRY_SCHEMA,
            I32_FORWARD: I32_FORWARD_SCHEMA,
        }[shared]
    if shared == REGIONS_F64:
        return REGION_F64_SCHEMA
    if shared == REGIONS:
        require(i32, "result regions require signed helpers")
        return REGION_SCHEMA
    return SHARED_SCHEMA if shared else I32_SCHEMA if i32 else SCHEMA


def capture_layout(i32, shared):
    arms = {
        REGIONS_F64: F64_ARMS, FULL_WRITE: FULL_WRITE_ARMS,
        I32_BOUNDS: I32_BOUNDS_ARMS, I32_EXACT: I32_EXACT_ARMS, I32_ENTRY: I32_ENTRY_ARMS,
        I32_FORWARD: I32_FORWARD_ARMS,
    }.get(shared, I32_ARMS if i32 else ARMS)
    return arms, tuple(f"{arm}-probe" for arm in arms if arm not in ("native", "c"))


def tracks_i32(i32, shared):
    # Retain explicit zero counts in both binary64 arms so the offline verifier
    # checks for accidental signed-helper selection. AI-authored by OpenAI GPT-6.2 Sol Fast.
    return i32 or shared == REGIONS_F64


def signed_helper(arm, shared):
    if shared in FULL_WRITE_PANELS:
        return arm == "on" or arm in FULL_WRITE_PANELS[shared]
    return shared != REGIONS_F64 and (arm == "i32" or (shared == REGIONS and arm == "on"))


def comparison_labels(shared):
    if shared == REGIONS_F64:
        return "f64", "regions"
    if shared == REGIONS:
        return "signed", "regions"
    if shared == FULL_WRITE:
        return "signed", "full_write"
    if shared == I32_BOUNDS:
        return "full_write", "i32_bounds"
    if shared == I32_EXACT:
        return "full_write", "i32_exact"
    if shared == I32_ENTRY:
        return "i32_exact", "i32_entry"
    if shared == I32_FORWARD:
        return "i32_entry", "i32_forward"
    return ("shared" if shared else "write"), "i32"


def build_settings(arm, shared=False):
    settings = transfer.build_settings(arm)
    settings.pop(transfer.SWITCH, None)
    if not shared and arm not in ("native", "c"):
        settings.update(dict.fromkeys(PREREQUISITES, "1"))
    mode = arm.removesuffix("-probe")
    if mode in WRITE_ARMS:
        settings[SHARED_SWITCH if shared else SWITCH] = "1"
    if signed_helper(mode, shared):
        settings[I32_SWITCH] = "1"
    if mode == REGION_ARMS.get(shared):
        settings[REGION_SWITCH] = "1"
    if mode in FULL_WRITE_PANELS.get(shared, ()):
        settings[FULL_WRITE_SWITCH] = "1"
    if shared == I32_BOUNDS and mode == I32_BOUNDS:
        settings[I32_BOUNDS_SWITCH] = "1"
    if mode in I32_EXACT_PANELS.get(shared, ()):
        settings[I32_EXACT_SWITCH] = "1"
    if mode in I32_ENTRY_PANELS.get(shared, ()):
        settings[I32_ENTRY_SWITCH] = "1"
    if shared == I32_FORWARD and mode == I32_FORWARD:
        settings[I32_FORWARD_SWITCH] = "1"
    return settings


def common_settings(root, out, cc):
    return dict(LC_ALL="C", CC=cc, BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
                BENDER_PATH=str(root / "lib"), BENDER_TOOLS=str(root / "tools"),
                XDG_CACHE_HOME=str(out / "cache"))


def tool_command(objdump, arm):
    return [objdump, "-d", "--no-show-raw-insn", arm]


def build_plan(root, out, cc, objdump, i32=False, shared=False):
    bender = str(root / "build/bender")
    plan = {}
    arms, _ = capture_layout(i32, shared)
    for arm in arms:
        argv = transfer.build_command(arm, bender, cc)
        settings = build_settings(arm, shared)
        if arm != "c":
            argv[-1] = str(out / arm)
            settings.update(CC=str(out / "record-cc"), BENDER_NATIVE_EXECUTORS="1",
                            PAIR_COUNT_CC_TRACE=str(out / f"{arm}.compiler-argv"))
        plan[arm] = dict(argv=argv, settings=settings, disassemble=tool_command(objdump, arm))
    return plan


def probe_build(arm, timed, objdump, out):
    # Re-emitting the launcher can reorder its core symbol table. Replay the
    # checked stock link command against the timed image's two C files.
    return dict(argv=probe_command(timed, out / arm), settings={}, disassemble=tool_command(objdump, arm))


def probe_order(i32=False, shared=False):
    _, probes = capture_layout(i32, shared)
    return [(n, arm) for n in SIZES for arm in probes]


def measured_orders(i32, shared=False):
    arms, _ = capture_layout(i32, shared)
    rename = dict(zip(ARMS, arms))
    for order in block_orders():
        yield [(n, rename[arm]) for n, arm in order]


def generated_files(arm):
    return (f"{arm}.c", f"{arm}-native/native.c")


def build_files(arm):
    files = (arm, f"{arm}.log", f"{arm}.disassembly")
    if arm == "c" or arm.endswith("-probe"):
        return files
    return (*files, *generated_files(arm), f"{arm}.compiler-argv")


def artifact_names(i32=False, shared=False):
    yield from CANONICAL
    arms, probes = capture_layout(i32, shared)
    for arm in (*arms, *probes):
        yield from build_files(arm)
    for block, order in enumerate([probe_order(i32, shared), *measured_orders(i32, shared)]):
        for n, arm in order:
            stem = run_stem(arm, n, block)
            yield f"{stem}.out"
            yield f"{stem}.err"


def artifact(directory, name):
    path = directory / name
    require(not path.is_symlink() and not path.parent.is_symlink() and path.is_file(),
            f"missing or linked capture artifact: {name}")
    return path.read_bytes()


def check_write_edges(arm, source, text, forward_sites=0):
    """Match the boxed and any forwarded write calls to the linked helper's address."""
    labels = list(re.finditer(rb"^([0-9a-f]+) <_?([^>]+)>:$", text, re.M))
    bodies = {}
    for i, label in enumerate(labels):
        if not re.fullmatch(rb"nx_(?:wpo_unboxed_)?[0-9]+", label[2]):
            continue
        end = labels[i + 1].start() if i + 1 < len(labels) else len(text)
        require(label[2] not in bodies, f"{arm}: ambiguous linked symbol")
        bodies[label[2]] = (int(label[1], 16), text[label.end():end])
    for site in re.finditer(re.escape(MARKER), source):
        callers = re.findall(rb"^static BenderNativeStep (nx_[0-9]+)\([^;\n]*\) \{$",
                             source[:site.start()], re.M)
        fragment = source[site.end():].partition(b"NX_BOUNDARY(")[0]
        call = re.search(rb"\bif \((nx_wpo_unboxed_[0-9]+)\(", fragment)
        require(call and call[1] in bodies, f"{arm}: missing linked write helper")
        target, body = bodies[call[1]]
        instructions = re.findall(rb"^[ \t]*([0-9a-f]+):[ \t]+(\S+)", body, re.M)
        require(len(instructions) > 1 and int(instructions[0][0], 16) == target
                and instructions[0][1] != b"ret", f"{arm}: empty linked write helper")
        require(callers and callers[-1] in bodies, f"{arm}: missing linked write caller")
        caller = bodies[callers[-1]][1]
        calls = re.findall(rb"^[ \t]*([0-9a-f]+):[ \t]+bl[ \t]+0x([0-9a-f]+)\b", caller, re.M)
        addresses = {int(address, 16) for address, to in calls if int(to, 16) == target}
        require(addresses, f"{arm}: missing linked write call")
        if forward_sites:
            require(len(addresses) >= 2, f"{arm}: missing separate linked forward write call")


def inspect_i32_entry(arm, mode, shared, source, fragments, forward_sites):
    expected = int(mode in I32_ENTRY_PANELS[shared])
    count = source.count(I32_ENTRY_MARKER)
    require(count == expected,
            f"{arm}: nonallocating i32 entry marker count must be {expected}, found {count}")
    gates = len(I32_ENTRY_GATE.findall(source))
    expected_gates = expected + forward_sites
    require(gates == expected_gates, f"{arm}: i32 entry gate count must be {expected_gates}, found {gates}")
    if expected:
        part = next(part for part in fragments if I32_ENTRY_MARKER in part)
        caller = part.rsplit(b"\nstatic BenderNativeStep ", 1)[-1]
        guard, call, _ = caller.partition(b"if (nx_wpo_unboxed_")
        code = re.sub(rb"/\*.*?\*/|//[^\n]*", b"", guard, flags=re.S)
        require(call and all(marker in guard for marker in (I32_ENTRY_MARKER, I32_EXACT_MARKER, I32_MARKER))
                and re.search(rb"(?:\bif\s*\(|&&)\s*" + I32_ENTRY_GATE.pattern, code),
                f"{arm}: expected nonallocating i32 entry marker and gate at the checked write call")
    return count


def inspect_i32_forward(arm, mode, source):
    """Require a separate earlier PUSH2 path to the same signed helper."""
    expected = int(mode == I32_FORWARD)
    count = source.count(I32_FORWARD_MARKER)
    require(count == expected,
            f"{arm}: i32 forward marker count must be {expected}, found {count}")
    if not expected:
        return count

    callers = re.split(rb"^static BenderNativeStep nx_[0-9]+\([^;\n]*\) \{$", source, flags=re.M)
    caller = next((part for part in callers[1:] if I32_FORWARD_MARKER in part), b"")
    pcs = re.split(rb"^L([0-9]+):;[^\n]*\n", caller, flags=re.M)
    sites = list(zip(pcs[1::2], pcs[2::2]))
    push_pc, push_body = next(((pc, body) for pc, body in sites if I32_FORWARD_MARKER in body), (b"", b""))
    call_pc, call_body = next(((pc, body) for pc, body in sites if I32_ENTRY_MARKER in body), (b"", b""))
    require(push_pc and call_pc and int(call_pc) - int(push_pc) in (1, 2)
            and caller.index(I32_FORWARD_MARKER) < caller.index(I32_ENTRY_MARKER),
            f"{arm}: expected i32 forward PUSH2 path at an earlier PC in the checked write caller")

    opener, _, forward = push_body.partition(I32_FORWARD_MARKER)
    forward = re.sub(rb"/\*.*?\*/|//[^\n]*", b"", forward, flags=re.S)
    gate = re.search(rb"\|\|\s*!bender_native_array_write_ok\(f, nxcallee_, &(nx_[0-9]+_code), 2, nxsp_\)"
                     rb"\)\s*NX_BOUNDARY\(" + push_pc + rb"\);", forward)
    call = re.search(rb"\bif \(!(nx_wpo_unboxed_[0-9]+)\(bender_unwrap_array\(nxarg0_\),"
                     rb"\s*bender_unwrap_array\(nxarg1_\),", forward)
    require(opener.rstrip().endswith(b"{") and gate and call and gate.end() < call.start(),
            f"{arm}: expected i32 forward gate and signed write call at PUSH2")

    legacy = re.sub(rb"/\*.*?\*/|//[^\n]*", b"", call_body, flags=re.S)
    old_gate = re.search(rb"&&\s*bender_native_array_write_ok\(f, nxcallee_, &(nx_[0-9]+_code), nxargc_,",
                         legacy)
    old_call = re.search(rb"\bif \((nx_wpo_unboxed_[0-9]+)\(", legacy)
    require(old_gate and old_call and old_gate.end() < old_call.start()
            and old_gate[1] == gate[1] and old_call[1] == call[1] and I32_MARKER in call_body,
            f"{arm}: i32 forward path must retain the original checked call to the same writer")
    return count


def inspect_builds(read, files, builds, i32, shared=False):
    sites, i32_sites, shared_sites, full_write_sites = {}, {}, {}, {}
    i32_bounds_sites, i32_exact_sites, i32_entry_sites, i32_forward_sites = {}, {}, {}, {}
    records_i32 = tracks_i32(i32, shared)
    for arm in builds:
        text = read(f"{arm}.disassembly")
        require(re.search(rb"^" + re.escape(arm.encode()) + rb":[ \t]+file format \S+", text, re.M)
                and re.search(rb"^[0-9a-f]+ <_?main>:\n[ \t]*[0-9a-f]+:[ \t]+\S", text, re.M),
                f"{arm}: missing linked disassembly of main")
        if arm != "c":
            mode = arm.removesuffix("-probe")
            _, native = generated_files(mode)
            source = read(native)
            fragments = source.split(b"NX_BOUNDARY(")
            sites[arm] = source.count(MARKER)
            require(bool(sites[arm]) == (mode in WRITE_ARMS),
                    f"{arm}: unexpected mutable-call emission ({sites[arm]} sites)")
            if shared:
                require(GUARDED_LENGTH_MARKER not in source, f"{arm}: unexpected guarded length marker")
                shared_sites[arm] = source.count(SHARED_MARKER)
                require(all(site.count(SHARED_MARKER) == site.count(MARKER) for site in fragments),
                        f"{arm}: expected shared storage markers at the corresponding write sites")
            if records_i32:
                i32_sites[arm] = source.count(I32_MARKER)
                signed = signed_helper(mode, shared)
                require(i32_sites[arm] == (sites[arm] if signed else 0)
                        and (not signed or all(site.count(I32_MARKER) == site.count(MARKER)
                                               for site in fragments)),
                        f"{arm}: expected checked i32 markers only at the corresponding write sites")
            if mode == REGION_ARMS.get(shared):
                write_marker = I32_MARKER if shared == REGIONS else SHARED_MARKER
                require(source.count(REGION_MARKER) == sites[arm] == 1 and
                        any(REGION_MARKER in part and write_marker in part and b"NX_RESULT_ENTER();" in part
                            for part in fragments),
                        f"{arm}: missing {'signed' if shared == REGIONS else 'binary64'} result region")
            else:
                require(REGION_MARKER not in source, f"{arm}: unexpected result region")
            count = source.count(FULL_WRITE_MARKER)
            expected_full_write = int(mode in FULL_WRITE_PANELS.get(shared, ()))
            require(count == expected_full_write,
                    f"{arm}: i32 full overwrite marker count must be {expected_full_write}, found {count}")
            full_write_sites[arm] = count
            count = source.count(I32_BOUNDS_MARKER)
            require(bool(count) == (shared == I32_BOUNDS and mode == I32_BOUNDS),
                    f"{arm}: unexpected i32 induction bounds marker count ({count})")
            i32_bounds_sites[arm] = count
            count = source.count(I32_EXACT_MARKER)
            expected_exact = int(mode in I32_EXACT_PANELS.get(shared, ()))
            require(count == expected_exact,
                    f"{arm}: exact i32 FP status marker count must be {expected_exact}, found {count}")
            if expected_exact:
                part = next(part for part in fragments if I32_EXACT_MARKER in part)
                caller = part.rsplit(b"\nstatic BenderNativeStep ", 1)[-1]
                require(I32_EXACT_MARKER in caller and I32_MARKER in caller,
                        f"{arm}: expected exact i32 FP status marker at the checked write call")
            i32_exact_sites[arm] = count
            forward_sites = 0
            if shared == I32_FORWARD:
                forward_sites = i32_forward_sites[arm] = inspect_i32_forward(arm, mode, source)
            if shared in I32_ENTRY_PANELS:
                i32_entry_sites[arm] = inspect_i32_entry(arm, mode, shared, source, fragments, forward_sites)
            if sites[arm]:
                check_write_edges(arm, source, text, forward_sites)
    # The negative probe can be byte-identical to the corresponding timed build.
    for mode in (arm for arm in builds if arm in WRITE_ARMS):
        pair = (mode, f"{mode}-probe")
        require(files[pair[0]] != files[pair[1]]
                and all(files[arm] not in (files[pair[0]], files[pair[1]])
                        for arm in builds if arm not in pair),
                f"{mode}: expected distinct write-enabled timed and probe images")
    evidence = dict(sites=sites)
    if records_i32:
        evidence["i32_sites"] = i32_sites
    if shared:
        arms, _ = capture_layout(i32, shared)
        require(sites["on"] == sites[arms[2]],
                "shared arms must emit the same number of write sites")
        evidence["shared_sites"] = shared_sites
    if shared in FULL_WRITE_PANELS:
        evidence["full_write_sites"] = full_write_sites
    if shared == I32_BOUNDS:
        evidence["i32_bounds_sites"] = i32_bounds_sites
    if shared in I32_EXACT_PANELS:
        evidence["i32_exact_sites"] = i32_exact_sites
    if shared in I32_ENTRY_PANELS:
        evidence["i32_entry_sites"] = i32_entry_sites
    if shared == I32_FORWARD:
        evidence["i32_forward_sites"] = i32_forward_sites
    return evidence


def check_output(stdout, stderr, exit_code, arm, n, expected, i32=False, shared=False):
    label = f"{arm} N={n}"
    require(type(exit_code) is int and exit_code == 0 and stdout == expected,
            f"{label}: execution or canonical stdout mismatch")
    lines = stderr.splitlines(keepends=True)
    if arm != "c" and lines and re.fullmatch(REGISTRATION, lines[0]):
        lines.pop(0)
    if not arm.endswith("-probe"):
        require(not lines, f"{label}: unexpected timed stderr")
        return {}

    mode = arm.removesuffix("-probe")
    region = mode == REGION_ARMS.get(shared)
    records_i32 = tracks_i32(i32, shared)
    rows = {"write_commits": WRITE, **I32_ROWS} if records_i32 else {"write_commits": WRITE}
    if shared == I32_FORWARD:
        rows["forward_hits"] = I32_FORWARD_ROW
    other = OTHER_PROBES if records_i32 else (*OTHER_PROBES, LEGACY_LENGTH)
    counts = {}
    for line in lines:
        if region and (match := REGION_ROW.fullmatch(line)):
            require("entries" not in counts, f"{label}: duplicate result region probe")
            counts["entries"], counts["recoveries"] = map(int, match.groups())
            continue
        for key, row in rows.items():
            match = row.fullmatch(line)
            if match:
                require(key not in counts, f"{label}: duplicate {key.split('_')[0]} probe row")
                counts[key] = int(match[1])
                break
        else:
            require(any(row.fullmatch(line) for row in other), f"{label}: malformed probe stderr: {line!r}")
    hits = counts.get("write_commits", 0)
    if mode in WRITE_ARMS:
        require(0 < hits <= math.factorial(n), f"{label}: write commits {hits} outside 1..{math.factorial(n)}")
    else:
        require(hits == 0, f"{label}: unexpected write commits {hits}")
    if records_i32:
        length = counts.get("length_hits", 0)
        if shared:
            # The shared emitter uses the same length counter for successful calls.
            require(length == hits, f"{label}: shared helper hits must equal write commits")
        else:
            require(length >= hits, f"{label}: length hits below write commits")
        if signed_helper(mode, shared):
            require(counts.get("i32_commits") == hits, f"{label}: i32 commits must equal write commits")
        else:
            require("i32_commits" not in counts, f"{label}: unexpected i32 probe row")
    if shared == I32_FORWARD:
        forward = counts.get("forward_hits", 0)
        if mode == I32_FORWARD:
            require(0 < forward <= counts["i32_commits"],
                    f"{label}: forward hits must be positive and at most i32 commits")
        else:
            require(forward == 0, f"{label}: unexpected forward probe row")
    if region:
        commits = "signed" if shared == REGIONS else "write"
        require(counts.get("entries") == hits and counts["recoveries"] <= hits,
                f"{label}: result region entries must match {commits} commits")
    metrics = (*rows, "entries", "recoveries") if shared in REGION_ARMS else rows
    return {key: counts.get(key, 0) for key in metrics}


def summarize(probes, blocks, i32=False, shared=False):
    arms, probe_arms = capture_layout(i32, shared)
    probe_fields = {"probe_hits": "write_commits"}
    if tracks_i32(i32, shared):
        probe_fields.update(I32_SUMMARY)
    if shared == I32_FORWARD:
        probe_fields["probe_forward_hits"] = "forward_hits"
    if shared in REGION_ARMS:
        probe_fields.update(result_entries="entries", result_recoveries="recoveries")
    summary = {
        field: {arm: {str(run["n"]): run[key] for run in probes if run["arm"] == arm}
                for arm in probe_arms}
        for field, key in probe_fields.items()
    }
    if arms == ARMS:
        summary["median_ms"], summary["wins"] = timings(blocks)
        return summary
    baseline, candidate = comparison_labels(shared)
    candidate_arm = arms[2]
    medians, wins = {}, {}
    for n in SIZES:
        if shared:
            commits = summary["probe_hits"]
            control_hits = commits["on-probe"][str(n)]
            candidate_hits = commits[f"{candidate_arm}-probe"][str(n)]
            require(control_hits == candidate_hits,
                    f"N={n}: shared arms must commit the same writes ({control_hits} vs {candidate_hits})")
        rows = transfer.panel_blocks(blocks, n)
        medians[str(n)] = {arm: statistics.median(row[arm] for row in rows) for arm in arms}
        wins[str(n)] = {
            f"{baseline}_vs_wpo": sum(row["on"] < row["off"] for row in rows),
            f"{candidate}_vs_wpo": sum(row[candidate_arm] < row["off"] for row in rows),
            f"{candidate}_vs_{baseline}": sum(row[candidate_arm] < row["on"] for row in rows),
        }
    return dict(summary, median_ms=medians, wins=wins)


def verify_report(directory, report, i32=False, shared=False):
    records_i32 = tracks_i32(i32, shared)
    keys = ("schema", "revision", "version", "platform", "root", "out", "cc", "objdump",
            "settings", "toolchain", "files", "builds", "sites", "probes", "blocks",
            "probe_hits", "median_ms", "wins")
    if records_i32:
        keys += ("i32_sites", *I32_SUMMARY)
    if shared:
        keys += ("shared_sites",)
    if shared in FULL_WRITE_PANELS:
        keys += ("full_write_sites",)
    if shared == I32_BOUNDS:
        keys += ("i32_bounds_sites",)
    if shared in I32_EXACT_PANELS:
        keys += ("i32_exact_sites",)
    if shared in I32_ENTRY_PANELS:
        keys += ("i32_entry_sites",)
    if shared == I32_FORWARD:
        keys += ("i32_forward_sites", "probe_forward_hits")
    if shared in REGION_ARMS:
        keys += ("result_entries", "result_recoveries")
    if shared in LOAD_PANELS:
        keys += ("loads",)
        loads = report.get("loads")
        require(isinstance(loads, list) and len(loads) == 8 and
                all(isinstance(load, list) and len(load) == 2 and
                    all(type(v) in (float, int) and 0 <= v < math.inf for v in load) for load in loads),
                "invalid one-minute loads")
    fields(report, keys, "results.json")
    require(report["schema"] == capture_schema(i32, shared), "wrong mutable-call capture schema")
    revision, version = report["revision"], report["version"]
    require(matches(revision, r"[0-9a-f]{40}") and matches(version, r"[^\r\n]+-[0-9a-f]{4,40}")
            and revision.startswith(version.rsplit("-", 1)[1]), "inconsistent Bender revision/version")
    require(matches(report["platform"], r"[^\r\n]+"), "missing capture platform")
    root, out = (original_path(report[key], key) for key in ("root", "out"))
    for key in ("cc", "objdump"):
        original_path(report[key], key)
    require(report["settings"] == common_settings(root, out, report["cc"]), "unexpected common settings")
    fields(report["toolchain"], transfer.TOOLCHAIN, "toolchain")
    for name, digest in report["toolchain"].items():
        hash_value(digest, name)

    files = report["files"]
    fields(files, artifact_names(i32, shared), "artifact hashes")

    def checked(name):
        raw = artifact(directory, name)
        require(sha256(raw) == files[name], f"SHA-256 mismatch: {name}")
        return raw

    for name, (_, canonical_digest) in CANONICAL.items():
        checked(name)
        require(files[name] == canonical_digest, f"noncanonical Fannkuch input: {name}")
    arms, probes = capture_layout(i32, shared)
    builds = (*arms, *probes)
    for arm in builds:
        for name in build_files(arm):
            checked(name)
    plan = build_plan(root, out, report["cc"], report["objdump"], i32, shared)
    for arm in arms[:-1]:
        timed = check_compile(checked(f"{arm}.compiler-argv"), root, out / arm, report["cc"])
        if arm != "native":
            probe = f"{arm}-probe"
            plan[probe] = probe_build(probe, timed, report["objdump"], out)
    require(report["builds"] == plan, "unexpected build command, disassembly command, or WPO settings")
    for key, counts in inspect_builds(checked, files, builds, i32, shared).items():
        require(same_record(report[key], counts), f"{key}: generated site count disagrees with source")
    expected = {n: checked(f"fannkuch.{n}.expected") for n in SIZES}
    probe_metrics = ("write_commits", *I32_ROWS) if records_i32 else ("write_commits",)
    if shared == I32_FORWARD:
        probe_metrics += ("forward_hits",)
    if shared in REGION_ARMS:
        probe_metrics += ("entries", "recoveries")

    def verify_runs(runs, order, block=0):
        require(isinstance(runs, list) and len(runs) == len(order), "incomplete launch sequence")
        for run, (n, arm) in zip(runs, order):
            metrics = ("elapsed_ms",) if block else probe_metrics
            fields(run, ("arm", "n", "argv", "exit", "binary", *metrics), f"{arm} N={n} launch")
            require(type(run["n"]) is int and run["n"] == n and run["arm"] == arm
                    and run["argv"] == [f"./{arm}", str(n)] and run["binary"] == files[arm],
                    f"{arm} N={n}: wrong launch order or image")
            stem = run_stem(arm, n, block)
            counts = check_output(checked(f"{stem}.out"), checked(f"{stem}.err"), run["exit"],
                                  arm, n, expected[n], i32, shared)
            if block:
                require(positive_ms(run["elapsed_ms"]), f"{stem}: invalid elapsed time")
            for key, count in counts.items():
                require(type(run[key]) is int and run[key] == count,
                        f"{stem}: {key.replace('_', ' ')} disagree with probe stderr")

    verify_runs(report["probes"], probe_order(i32, shared))
    order = list(measured_orders(i32, shared))
    blocks = report["blocks"]
    require(isinstance(blocks, list) and len(blocks) == len(order), "expected eight measured blocks")
    for block, (runs, launches) in enumerate(zip(blocks, order), 1):
        verify_runs(runs, launches, block)
    summary = summarize(report["probes"], blocks, i32, shared)
    for key, value in summary.items():
        require(same_record(report[key], value), f"{key} disagrees with retained runs")
    return report


def verify(directory, i32=False, shared=False):
    require(not directory.is_symlink(), "linked capture directory")
    report = json.loads(artifact(directory, "results.json"), object_pairs_hook=unique_object)
    return verify_report(directory, report, i32, shared)


def command_paths(root, out):
    """Resolve the paths used by the captured commands and recorded in their receipts."""
    def executable(name):
        path = shutil.which(name)
        require(path, f"executable not found: {name}")
        return str(Path(path).absolute())

    return root, out, executable(os.environ.get("CC", "cc")), executable("objdump")


def measure(out, i32=False, shared=False):
    def git_revision():
        require(not subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT),
                "use a clean checkout for measurement")
        return subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()

    require(not out.exists() and not out.is_symlink(), f"--out must be fresh: {out}")
    require(not out.is_relative_to(ROOT), "use a capture directory outside the checkout")
    toolchain = transfer.toolchain_hashes()
    revision = git_revision()
    root, recorded_out, cc, objdump = command_paths(ROOT, out)
    settings = common_settings(root, recorded_out, cc)
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_", "CCC_"))}
    env.update(settings)
    out.mkdir(parents=True)
    (out / "cache").mkdir()
    files = {}

    def retain(name, raw):
        (out / name).write_bytes(raw)
        files[name] = sha256(raw)

    def run(argv, overrides=None):
        return subprocess.run(argv, cwd=out, env={**env, **(overrides or {})},
                              stdin=subprocess.DEVNULL, capture_output=True, timeout=TIMEOUT)

    for name, (path, digest) in CANONICAL.items():
        raw = path.read_bytes()
        require(sha256(raw) == digest, f"noncanonical Fannkuch input: {path}")
        retain(name, raw)
    expected = {n: artifact(out, f"fannkuch.{n}.expected") for n in SIZES}
    cli = run([str(root / "build/bender"), "-v"])
    cli.check_returncode()
    version = cli.stdout.decode().strip()
    require(matches(version, r"[^\r\n]+-[0-9a-f]{4,40}")
            and revision.startswith(version.rsplit("-", 1)[1]), "Bender build does not match checkout revision")
    record_compiler(out / "record-cc", cc)
    plan = build_plan(root, recorded_out, cc, objdump, i32, shared)
    arms, probe_arms = capture_layout(i32, shared)
    builds = (*arms, *probe_arms)
    for arm in builds:
        if arm.endswith("-probe"):
            parent = arm.removesuffix("-probe")
            timed = check_compile(artifact(out, f"{parent}.compiler-argv"), root, recorded_out / parent, cc)
            plan[arm] = probe_build(arm, timed, objdump, recorded_out)
        build = plan[arm]
        result = run(build["argv"], build["settings"])
        (out / f"{arm}.log").write_bytes(result.stdout + result.stderr)
        require(result.returncode == 0, f"{arm}: build failed, see {out / (arm + '.log')}")
        disassembly = run(build["disassemble"])
        disassembly.check_returncode()
        (out / f"{arm}.disassembly").write_bytes(disassembly.stdout)
        for name in build_files(arm):
            files[name] = sha256(artifact(out, name))
    sites = inspect_builds(lambda name: artifact(out, name), files, builds, i32, shared)

    def launch(n, arm, block=0):
        argv = [f"./{arm}", str(n)]
        if block:
            start = time.perf_counter_ns()
        result = run(argv)
        elapsed = (time.perf_counter_ns() - start) / 1e6 if block else None
        stem = run_stem(arm, n, block)
        retain(f"{stem}.out", result.stdout)
        retain(f"{stem}.err", result.stderr)
        counts = check_output(result.stdout, result.stderr, result.returncode, arm, n, expected[n], i32, shared)
        receipt = dict(arm=arm, n=n, argv=argv, exit=result.returncode, binary=files[arm])
        return dict(receipt, elapsed_ms=elapsed) if block else dict(receipt, **counts)

    probes = [launch(n, arm) for n, arm in probe_order(i32, shared)]
    blocks, loads = [], []
    for block, order in enumerate(measured_orders(i32, shared), 1):
        if shared in LOAD_PANELS:
            before = os.getloadavg()[0]
        blocks.append([launch(n, arm, block) for n, arm in order])
        if shared in LOAD_PANELS:
            loads.append([before, os.getloadavg()[0]])
    require(transfer.toolchain_hashes() == toolchain and git_revision() == revision
            and all(sha256(path.read_bytes()) == digest for path, digest in CANONICAL.values()),
            "checkout, canonical inputs or Bender toolchain changed during capture")
    report = dict(schema=capture_schema(i32, shared), revision=revision, version=version,
                  platform=platform.platform(),
                  root=str(root), out=str(recorded_out), cc=cc, objdump=objdump, settings=settings, builds=plan,
                  toolchain=toolchain, files=files, **sites, probes=probes, blocks=blocks,
                  **summarize(probes, blocks, i32, shared))
    if shared in LOAD_PANELS:
        report["loads"] = loads
    verify_report(out, report, i32, shared)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report


def export_csv(report, destination):
    schema = report["schema"]
    shared = {
        REGION_SCHEMA: REGIONS, REGION_F64_SCHEMA: REGIONS_F64, FULL_WRITE_SCHEMA: FULL_WRITE,
        I32_BOUNDS_SCHEMA: I32_BOUNDS, I32_EXACT_SCHEMA: I32_EXACT, I32_ENTRY_SCHEMA: I32_ENTRY,
        I32_FORWARD_SCHEMA: I32_FORWARD,
        SHARED_SCHEMA: True,
    }.get(schema, False)
    i32 = schema in (I32_SCHEMA, SHARED_SCHEMA, REGION_SCHEMA) or shared in FULL_WRITE_PANELS
    records_i32 = tracks_i32(i32, shared)
    arms, _ = capture_layout(i32, shared)
    labels = SHARED_LABELS if shared else I32_LABELS if i32 else ARM_LABELS
    baseline, candidate = comparison_labels(shared)
    candidate_arm = arms[2]
    if shared == REGIONS:
        labels = {**labels, "on": "wpo+shared+i32", "i32": "wpo+shared+i32+regions"}
    elif shared == REGIONS_F64:
        labels = {**labels, "on": "wpo+shared+f64", "regions": "wpo+shared+f64+regions"}
    elif shared == FULL_WRITE:
        labels = {**labels, "on": "wpo+shared+i32", FULL_WRITE: "wpo+shared+i32+full-write"}
    elif shared == I32_BOUNDS:
        labels = {**labels, "on": "wpo+shared+i32+full-write", I32_BOUNDS: "wpo+shared+i32+full-write+bounds"}
    elif shared == I32_EXACT:
        labels = {**labels, "on": "wpo+shared+i32+full-write", I32_EXACT: "wpo+shared+i32+full-write+exact"}
    elif shared == I32_ENTRY:
        labels = {**labels, "on": "wpo+shared+i32+full-write+exact",
                  I32_ENTRY: "wpo+shared+i32+full-write+exact+entry"}
    elif shared == I32_FORWARD:
        labels = {**labels, "on": "wpo+shared+i32+full-write+exact+entry",
                  I32_FORWARD: "wpo+shared+i32+full-write+exact+entry+forward"}
    with destination.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        columns = ("revision", "platform", "block", "position", "n", "arm", "elapsed_ms",
                   "median_ms", "write_sites", "probe_write_commits", f"{baseline}_wins_vs_wpo", "binary_sha256")
        if records_i32:
            columns += ("i32_sites", "probe_length_hits", "probe_i32_commits",
                         f"{candidate}_wins_vs_wpo", f"{candidate}_wins_vs_{baseline}")
        if shared:
            columns += ("shared_sites",)
        if shared in FULL_WRITE_PANELS:
            columns += ("full_write_sites",)
        if shared == I32_BOUNDS:
            columns += ("i32_bounds_sites",)
        if shared in I32_EXACT_PANELS:
            columns += ("i32_exact_sites",)
        if shared in I32_ENTRY_PANELS:
            columns += ("i32_entry_sites",)
        if shared == I32_FORWARD:
            columns += ("i32_forward_sites", "probe_forward_hits")
        if shared in REGION_ARMS:
            columns += ("result_entries", "result_recoveries")
        if shared in LOAD_PANELS:
            columns += ("load_before_1m", "load_after_1m")
        writer.writerow(columns)
        for block, runs in enumerate(report["blocks"], 1):
            for index, run in enumerate(runs):
                arm, n = run["arm"], str(run["n"])
                probe_arm, wins = f"{arm}-probe", report["wins"][n]
                baseline_wins = wins[f"{baseline}_vs_wpo"] if records_i32 else wins
                row = (report["revision"], report["platform"], block, index % len(arms) + 1, n, labels[arm],
                       run["elapsed_ms"], report["median_ms"][n][arm], report["sites"].get(arm, 0),
                       report["probe_hits"].get(probe_arm, {}).get(n),
                       baseline_wins if arm == "on" else None, run["binary"])
                if records_i32:
                    row += (report["i32_sites"].get(arm, 0),
                            report["probe_length_hits"].get(probe_arm, {}).get(n),
                            report["probe_i32_hits"].get(probe_arm, {}).get(n),
                             wins[f"{candidate}_vs_wpo"] if arm == candidate_arm else None,
                             wins[f"{candidate}_vs_{baseline}"] if arm == candidate_arm else None)
                if shared:
                    row += (report["shared_sites"].get(arm, 0),)
                if shared in FULL_WRITE_PANELS:
                    row += (report["full_write_sites"].get(arm, 0),)
                if shared == I32_BOUNDS:
                    row += (report["i32_bounds_sites"].get(arm, 0),)
                if shared in I32_EXACT_PANELS:
                    row += (report["i32_exact_sites"].get(arm, 0),)
                if shared in I32_ENTRY_PANELS:
                    row += (report["i32_entry_sites"].get(arm, 0),)
                if shared == I32_FORWARD:
                    row += (report["i32_forward_sites"].get(arm, 0),
                            report["probe_forward_hits"].get(probe_arm, {}).get(n))
                if shared in REGION_ARMS:
                    row += (report["result_entries"].get(probe_arm, {}).get(n),
                            report["result_recoveries"].get(probe_arm, {}).get(n))
                if shared in LOAD_PANELS:
                    row += tuple(report["loads"][block - 1])
                writer.writerow(row)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", type=Path, help="measure into a fresh directory")
    mode.add_argument("--verify", type=Path, help="verify a retained capture offline")
    parser.add_argument("--i32", action="store_true",
                        help="compare WPO, WPO+write, WPO+write+i32 and C")
    parser.add_argument("--shared", action="store_true",
                        help="use shared array storage instead of the length-write experiment (requires --i32)")
    comparison = parser.add_mutually_exclusive_group()
    comparison.add_argument("--regions", action="store_true",
                            help="compare WPO, shared signed, shared signed with result regions, and C")
    comparison.add_argument("--regions-f64", action="store_true",
                            help="compare WPO, shared binary64, shared binary64 with result regions, and C")
    comparison.add_argument("--full-write", action="store_true",
                            help="compare WPO, shared signed, shared signed with i32 full overwrite, and C")
    comparison.add_argument("--i32-bounds", action="store_true",
                            help="compare WPO, i32 full overwrite, full overwrite with induction bounds, and C")
    comparison.add_argument("--i32-exact", action="store_true",
                            help="compare WPO, i32 full overwrite, full overwrite without FP status save/restore "
                                 "for proven exact operations, and C")
    comparison.add_argument("--i32-entry", action="store_true",
                            help="compare WPO, i32 full overwrite with exact FP status, "
                                 "the same with nonallocating entry, and C")
    comparison.add_argument("--i32-forward", action="store_true",
                            help="compare WPO, i32 full overwrite with exact FP status and nonallocating entry, "
                                 "the same with PUSH2 forwarding, and C")
    parser.add_argument("--csv", type=Path, help="export verified samples to a new CSV")
    args = parser.parse_args(argv)
    if args.i32_forward:
        args.i32, args.shared = True, I32_FORWARD
    elif args.i32_entry:
        args.i32, args.shared = True, I32_ENTRY
    elif args.i32_exact:
        args.i32, args.shared = True, I32_EXACT
    elif args.i32_bounds:
        args.i32, args.shared = True, I32_BOUNDS
    elif args.full_write:
        args.i32, args.shared = True, FULL_WRITE
    elif args.regions:
        args.i32, args.shared = True, REGIONS
    elif args.regions_f64:
        if args.i32:
            parser.error("--regions-f64 cannot be combined with --i32")
        args.shared = REGIONS_F64
    if args.csv is not None and args.verify is None:
        parser.error("--csv requires --verify")
    if args.shared is True and not args.i32:
        parser.error("--shared requires --i32")
    try:
        report = (measure(args.out.parent.resolve() / args.out.name, args.i32, args.shared)
                  if args.out else verify(args.verify, args.i32, args.shared))
        if args.csv is not None:
            export_csv(report, args.csv)
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    keys = ("probe_hits", *I32_SUMMARY, "median_ms", "wins") if tracks_i32(args.i32, args.shared) else (
        "probe_hits", "median_ms", "wins")
    if args.shared == I32_FORWARD:
        keys += ("probe_forward_hits",)
    if args.shared in REGION_ARMS:
        keys += ("result_entries", "result_recoveries")
    if args.shared in LOAD_PANELS:
        keys += ("loads",)
    print(json.dumps({key: report[key] for key in keys}, indent=2))


if __name__ == "__main__":
    main()
