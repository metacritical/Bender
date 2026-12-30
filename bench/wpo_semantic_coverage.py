"""Census shared semantic SSA and emitted machine-frame C for 14 benchmark apps.

AI-authored by OpenAI GPT-6.2 Sol Fast. Requires a current build/bender
(override its directory with WPO_MACHINE_BUILD) and the tracked benchmark
sources. Run `python3 -B bench/wpo_semantic_coverage.py --out NEW_DIR`.
Use --analysis-only to skip native C generation.
Use --machine-captures to count guarded captured frames separately from
other frames and local spans. The Mandelbrot control compares the original
descriptor words with capture specialization off and on, with machine i32
disabled for both control emissions. A diagnosed refusal in the application
census with machine i32 enabled remains visible in its emission report.

Each unit is analyzed in its own lexical-path namespace. "Verified SSA rows"
includes control rows as well as computed values. A missing capture is
separate from a compiler or verifier refusal. The shared storage cut and its
predicate/i32 refinements are plans. Indexed origins name possible call sites;
they prove neither a concrete array receiver nor safe lowering.

The profile-free callgraph native-library emitter is a separate run. Its IDs
are local to that run. It emits guarded C; this census never links that C,
executes a benchmark workload, collects runtime hits, or measures timings.
The callgraph may load imports and execute macros as part of compilation.
"""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from bench_all import ROOT
from wpo_sites import GAME, extended_cases, game_case


CONTROL = ROOT / "test/fixtures/wpo-aot-machine.ben"
LOCAL_CONTROL = ROOT / "test/fixtures/wpo-aot-local-numbers.ben"
REFUSAL = ROOT / "test/fixtures/wpo-semantic-refusal.ben"
PROBE = ROOT / "bench/wpo-semantic-coverage.ben"
CALLGRAPH = ROOT / "tools/callgraph.ben"
CAPTURE_SWITCH = "BENDER_WPO_MACHINE_CAPTURES"
CAPTURE_GUARD = b"/* WPO machine capture guard */"
LOAD_UPVALUE = 45  # JOP_LOAD_UPVALUE in src/include/bender.h
MANDEL_ITER = "mandel-iter"
SETTINGS = {
    "BENDER_JIT": "off",
    "BENDER_NO_PROFILE": "1",
    "BENDER_NUM_THREADS": "1",
    "BENDER_NATIVE_EXECUTORS": "1",
    "BENDER_WPO_INCREMENTAL": "0",
    "BENDER_WPO_PGO": "1",
    "BENDER_WPO_SCALAR": "1",
    "BENDER_WPO_AOT_MACHINE": "1",
    "BENDER_WPO_AOT_RECOVERY": "1",
    "BENDER_WPO_GLOBAL_PREDICATES": "1",
    "BENDER_WPO_GLOBAL_I32": "1",
    "BENDER_WPO_INDEXED_ORIGINS": "1",
    "BENDER_WPO_MACHINE_PREDICATES": "1",
    "BENDER_WPO_MACHINE_I32": "1",
    "BENDER_WPO_NOTES": "1",
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def run_logged(cli, arguments, env, log):
    with log.open("xb") as output:
        result = subprocess.run([cli, *arguments], cwd=ROOT, env=env, timeout=240,
                                stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT)
    text = log.read_text(errors="replace")
    if result.returncode:
        raise RuntimeError(f"{log}: exit {result.returncode}\n" + "\n".join(text.splitlines()[-20:]))
    return text


def original_descriptor(native, ident):
    tag = f"nx_{ident}".encode()
    words = re.findall(rb"^static const uint32_t " + tag + rb"_words\[\] = \{(\d+(?:,\d+)*)\};$",
                       native, re.M)
    shape = re.findall(rb"^static const BenderNativeCode " + tag + rb"_code = \{" + tag
                       + rb"," + tag + rb"_words," + tag + rb"_constants,[^,\n]+,(\d+),(\d+),",
                       native, re.M)
    if len(words) != 1 or len(shape) != 1 or len(words[0].split(b",")) != int(shape[0][0]):
        raise ValueError(f"missing or inconsistent original descriptor for frame {ident}")
    return words[0], int(shape[0][1])


def captured_frames(native, log, frames):
    """Tie each capture marker to one machine frame, recovery, and original descriptor.

    AI-authored by OpenAI GPT-6.2 Sol Fast.
    """
    by_id = {frame["id"]: frame for frame in frames}
    recoveries = re.findall(r"^wpo-machine-recovery (\d+) (.+) slots=(\d+)$", log, re.M)
    captured = []
    adapters = re.findall(rb"^static int nx_machine_(\d+)\([^\n]+\) \{\n(.*?)^\}", native,
                          re.M | re.S)
    for raw_id, body in adapters:
        markers = body.count(CAPTURE_GUARD)
        if not markers and b"frame->func->envs[" not in body:
            continue
        ident = int(raw_id)
        frame = by_id[ident]
        if markers != 1 or b"frame->func->envs[" not in body:
            raise ValueError(f"invalid capture guard marker for frame {ident}")
        words, slots = original_descriptor(native, ident)
        expected = f"const BenderNativeCode *expected = &nx_{ident}_code;".encode()
        exact = b"memcmp(d->bytecode, code->words, sizeof(*code->words) * code->length)) return 0;"
        checks = (expected, b"code != expected", b"d->bytecode_length != code->length", exact)
        if (not all(part in body for part in checks)
                or not any(int(word) & 255 == LOAD_UPVALUE for word in words.split(b","))):
            raise ValueError(f"missing exact original-bytecode guard for frame {ident}")
        hook = re.search(rb"^#ifdef NX_MACHINE_FRAME_" + raw_id + rb"\n(.*?)^}", native, re.M | re.S)
        call = b"int status = nx_machine_" + raw_id + b"(f, d, s, &edges);"
        matching = [(name, int(count)) for key, name, count in recoveries if int(key) == ident]
        if (matching != [(frame["name"], slots)] or not hook or call not in hook[1]
                or b"NX_EXIT(-1 - status,BENDER_NATIVE_INTERRUPT);" not in hook[1]):
            raise ValueError(f"missing or inconsistent recovery for captured frame {ident}")
        captured.append({**frame, "recovery-slots": slots, "original-words-sha256": digest(words)})
    if native.count(CAPTURE_GUARD) != len(captured):
        raise ValueError("capture guard marker outside a machine-frame adapter")
    return captured


def machine_emission(native, log, machine_captures=False):
    """Require the emitter's report, C body, adapter, and executor hook to agree."""
    records = re.findall(r"^wpo-machine-frame (\d+) (.+) return=(\d+) polls=(\d+) weighted=(\d+)$",
                         log, re.M)
    ids = sorted(int(ident) for ident, *_ in records)
    source_patterns = (
        rb"^#define NX_MACHINE_FRAME_(\d+) 1$",
        rb"^static int machine_fn_(\d+)\([^\n]+\) \{$",
        rb"^static int nx_machine_(\d+)\([^\n]+\) \{$",
        rb"^[ \t]+int status = nx_machine_(\d+)\(f, d, s, &edges\);$",
    )
    if len(ids) != len(set(ids)) or any(
            ids != sorted(map(int, re.findall(pattern, native, re.M))) for pattern in source_patterns):
        raise ValueError("machine-frame log and generated C disagree")
    if any(int(weighted) for _, _, _, _, weighted in records):
        raise ValueError("unexpected profile weights in profile-free machine emission")
    # Count local lowering only when the nomination, emitted span and live
    # hook agree. A completed storage plan alone says nothing about codegen.
    # AI-authored by OpenAI GPT-6.3 Astra.
    local = re.findall(r"^wpo-local-numbers (\d+) (.+) pc=(\d+) resume=(\d+) ssa=", log, re.M)
    spans = re.findall(r"^wpo-machine-span (\d+) (.+) pc=(\d+) resume=(\d+)$", log, re.M)
    guarded = re.findall(r"^wpo-loop-guards (\d+) (.+) pc=(\d+) resume=(\d+) ssa=", log, re.M)
    if (Counter(guarded) - Counter(local)
            or native.count(b"/* WPO guarded loop arithmetic */") != len(guarded)):
        raise ValueError("guarded loop markers and local spans disagree")
    if (Counter(local) != Counter(spans) or len(set(local)) != len(local)
            or native.count(b"/* WPO local binary64 storage */") != len(local)):
        raise ValueError("local storage markers and machine span reports disagree")
    for ident, _, pc, _ in local:
        if native.count(f"if (nx_{ident}_span_{pc}(s))".encode()) != 1:
            raise ValueError(f"missing or duplicate local span hook at {ident}:{pc}")
    report = {
        "status": "emitted-c",
        "native-c-sha256": digest(native),
        "frames": [{"id": int(ident), "name": name, "return-pc": int(pc), "polls": int(polls)}
                   for ident, name, pc, polls, _ in records],
        "local-spans": [{"id": int(i), "name": n, "pc": int(p), "resume": int(r)}
                         for i, n, p, r in local],
        "guarded-loop-spans": [{"id": int(i), "name": n, "pc": int(p), "resume": int(r)}
                                for i, n, p, r in guarded],
        "frame-refusal-diagnostics": re.findall(r"^wpo-machine-refused (.+)$", log, re.M),
        "predicate-markers": native.count(b"/* machine-predicates: "),
        "i32-markers": native.count(b"/* machine-i32: "),
    }
    if machine_captures:
        report["captured-frames"] = captured_frames(native, log, report["frames"])
    elif CAPTURE_GUARD in native:
        raise ValueError("capture guard emitted without machine-captures opt-in")
    return report


def emit_machine(cli, directory, relative_source, settings):
    generated = directory / "native"
    log = run_logged(cli, ["--no-jit", CALLGRAPH, relative_source, "--emit-native-lib", generated],
                     settings, directory / "emission.log")
    native = (generated / "native.c").read_bytes()
    return machine_emission(native, log, settings.get(CAPTURE_SWITCH) == "1")


def census(cli, directory, source, env, analysis_only):
    directory.mkdir()
    relative_source = source.relative_to(ROOT)
    settings = {**env, "TMPDIR": str(directory), "XDG_CACHE_HOME": str(directory)}
    output = directory / "registry.json"
    run_logged(cli, ["--no-jit", PROBE, relative_source, output], settings, directory / "capture.log")
    report = json.loads(output.read_text())
    for unit in [report["entry"], *report["imports"]]:
        check_arithmetic(unit)
        check_dispatch(unit)
        check_array_entries(unit)
    report["source-sha256"] = digest(source.read_bytes())
    if analysis_only:
        report["machine-emission"] = {"status": "skipped"}
    else:
        report["machine-emission"] = emit_machine(cli, directory, relative_source, settings)
    return report


def check_arithmetic(unit):
    """Reconcile the storage census with independent counts from the verified graphs.

    AI-authored by OpenAI GPT-6.3 Astra.
    """
    storage = unit["analysis"]["storage"]
    if storage["status"] != "ok":
        return
    expected = {tuple(d["path"]): d for d in unit["definitions"] if d["capture"] == "verified"}
    for body in storage["arithmetic"]:
        definition = expected.pop(tuple(body["path"]))
        sites = body["sites"]
        ops = {op: n for op, n in definition["ops"].items() if op in ("add", "sub", "mul", "div")}
        if (Counter(site["op"] for site in sites) != ops
                or len({site["id"] for site in sites}) != len(sites)):
            raise ValueError(f"inconsistent arithmetic coverage: {definition['name']}")
    if expected:
        raise ValueError(f"missing verified arithmetic bodies: {list(expected)}")


def check_dispatch(unit):
    """Reconcile call selection with verified bodies and semantic targets.

    AI-authored by OpenAI GPT-6.3 Astra.
    """
    storage = unit["analysis"]["storage"]
    if storage["status"] != "ok":
        return
    semantic = unit["analysis"]["semantic"]
    bodies = {tuple(d["path"]): d for d in unit["definitions"] if d["capture"] == "verified"}
    pending = Counter({path: d["ops"].get("call", 0) for path, d in bodies.items()})
    seen = set()
    resolved = 0
    for site in storage["dispatch"]:
        path = tuple(site["path"])
        key = (path, site["id"])
        rows = bodies[path]["ssa-rows"]
        if (key in seen or not site["inputs"] or not bodies[path]["ops"].get(site["callee-op"])
                or any(type(i) is not int or not 0 <= i < rows for i in [site["id"], *site["inputs"]])):
            raise ValueError(f"invalid dispatch operands or duplicate call: {key}")
        seen.add(key)
        pending[path] -= 1
        kind = site["kind"]
        reason = site.get("reason")
        if kind in ("private", "boxed-target"):
            resolved += 1
            if (tuple(site["target"]) not in bodies or site.get("intrinsic") is not None
                    or (kind == "private" and reason is not None)
                    or (kind == "boxed-target" and reason not in ("open-entry", "unknown-effects"))):
                raise ValueError(f"invalid lexical dispatch: {key}")
        elif site.get("target") is not None:
            raise ValueError(f"unexpected lexical target: {key}")
        elif kind == "builtin":
            if (site["intrinsic"] != "length" or len(site["inputs"]) != 2
                    or site["proof"] not in ("pair-lengths", "immutable-lengths")):
                raise ValueError(f"invalid builtin dispatch: {key}")
        elif kind != "generic" or reason != "unknown-target":
            raise ValueError(f"unknown call disposition: {key}")
    if (any(pending.values()) or resolved != semantic["lexical-call-targets"]
            or len(seen) - resolved != semantic["calls-without-lexical-target"]):
        raise ValueError(f"inconsistent dispatch coverage: {unit['source']}")


def check_array_entries(unit):
    """Keep conditional per-body array decisions separate from ordinary call counts."""
    storage = unit["analysis"]["storage"]
    calls = {(tuple(s["path"]), s["id"]): s for s in storage.get("dispatch", [])}
    arity = {"array-invoke": 2, "get": 3, "in": 3, "put": 4, "length": 2}
    for body in unit["definitions"]:
        if body["capture"] != "verified":
            continue
        entry = body["array-entry"]
        if entry["status"] == "refused" and entry.get("reason"):
            continue
        path = tuple(body["path"])
        guards = entry["guards"]
        if (entry["status"] != "ok" or guards != sorted(set(guards))
                or any(type(i) is not int or not 0 <= i < body["ops"].get("param", 0) for i in guards)):
            raise ValueError(f"invalid array guards: {path}")
        seen = set()
        for site in entry["candidates"]:
            op, inputs = site["intrinsic"], site["inputs"]
            fallback = site["fallback"]
            key = path, site["id"]
            if (not guards or key in seen or site["kind"] != "guarded-array" or site["guard"] != "array"
                    or len(inputs) != arity.get(op) or site["receiver"] != inputs[int(op != "array-invoke")]
                    or fallback["kind"] != "generic" or fallback["reason"] != "unknown-target"
                    or any(site[k] != fallback[k] for k in ("inputs", "pc", "block"))
                    or not {"throw", "suspend", "unknown"}.issubset(site["effects"])
                    or (storage["status"] == "ok" and
                        (key not in calls or any(calls[key].get(k) != v for k, v in fallback.items())))):
                raise ValueError(f"inconsistent guarded array dispatch: {key}")
            seen.add(key)
        slot = entry["slot-plan"]
        if "reason" not in slot and (
                not seen or slot["width"] not in ("i32", "binary64") or slot["sites"] != len(seen)
                or [i for i, kind in enumerate(slot["guards"]) if kind == "array"] != guards):
            raise ValueError(f"inconsistent array slot plan: {path}")


def check_control(report, analysis_only, refused=False):
    entry = report["entry"]
    captures = entry["capture"]
    analysis = entry["analysis"]
    indexed = analysis["indexed-origins"]
    # Array constructors now have their own verified rows. Keep a separate
    # refusal with a verified child. AI-authored by OpenAI GPT-6.3 Astra.
    if (bool(captures.get("compiler-refused")) != refused or not entry["verified-ssa-rows"]
            or captures.get("verifier-refused") or captures.get("missing")
            or (not refused and not analysis["semantic"].get("fact-types", {}).get("array"))
            or (refused and entry["compiler-refusals"] != {"constructor": 1})
            or analysis["semantic"]["status"] != "ok" or indexed["status"] != "ok"
            or not indexed["parameter-backed-by-op"].get("put")
            or not analysis["semantic"]["bodies-with-unknown-effects"]):
        raise ValueError(f"unexpected SSA control result (refused={refused}): {captures}")
    if not analysis_only and not report["machine-emission"]["frames"]:
        raise ValueError("control did not emit a machine frame")
    if not refused:
        sites = [s for body in analysis["storage"]["arithmetic"] for s in body["sites"]]
        if not any(s["proved"] for s in sites) or not any(s["unproved-inputs"] for s in sites):
            raise ValueError("control needs both grounded arithmetic and unproved inputs")


def check_mandel_capture(report, allow_refusal=False):
    frames = [frame for frame in report["frames"] if frame["name"] == MANDEL_ITER]
    captured = [frame for frame in report["captured-frames"] if frame["name"] == MANDEL_ITER]
    if len(frames) == len(captured) == 1:
        return captured[0]
    refusals = [reason for reason in report["frame-refusal-diagnostics"]
                if re.fullmatch(rf"\d+ {MANDEL_ITER} .+", reason)]
    if allow_refusal and not frames and not captured and len(refusals) == 1:
        return None
    raise ValueError(f"expected one guarded {MANDEL_ITER} frame: {frames}, {refusals}")


def mandel_capture_control(cli, directory, source, env):
    directory.mkdir()
    settings = {key: value for key, value in env.items() if key != CAPTURE_SWITCH}
    settings["BENDER_WPO_MACHINE_I32"] = "0"
    relative_source = source.relative_to(ROOT)
    observed = {}
    for arm, flags in (("off", {}), ("on", {CAPTURE_SWITCH: "1"})):
        path = directory / arm
        path.mkdir()
        observed[arm] = emit_machine(cli, path, relative_source, {
            **settings, **flags, "TMPDIR": str(path), "XDG_CACHE_HOME": str(path),
        })
    if any(frame["name"] == MANDEL_ITER for frame in observed["off"]["frames"]):
        raise ValueError(f"unexpected {MANDEL_ITER} machine frame without captures")
    captured = check_mandel_capture(observed["on"])
    original = directory / "off/native"
    manifest = (original / "native-executors.txt").read_text()
    ids = re.findall(rf"^(\d+) {MANDEL_ITER}$", manifest, re.M)
    if len(ids) != 1:
        raise ValueError(f"expected one original {MANDEL_ITER} executor: {ids}")
    words, slots = original_descriptor((original / "native.c").read_bytes(), int(ids[0]))
    if digest(words) != captured["original-words-sha256"] or slots != captured["recovery-slots"]:
        raise ValueError(f"capture specialization changed the original {MANDEL_ITER} descriptor")
    return {"settings": {"BENDER_WPO_MACHINE_I32": "0"}, **observed}


def print_case(name, report):
    entry = report["entry"]
    capture = entry["capture"]
    analysis = entry["analysis"]
    facts = analysis["semantic"]
    storage = analysis["storage"]
    indexed = analysis["indexed-origins"]
    machine = report["machine-emission"]
    sites = [s for body in storage.get("arithmetic", []) for s in body["sites"]]
    arrays = [d["array-entry"] for d in entry["definitions"] if d["capture"] == "verified"]
    captures = ("captured C frames", len(machine["captured-frames"])) if "captured-frames" in machine else ()
    print(name, "verified", capture.get("verified", 0), "SSA rows", entry["verified-ssa-rows"],
          "compiler refused", capture.get("compiler-refused", 0),
          "verifier refused", capture.get("verifier-refused", 0),
          "missing", capture.get("missing", 0),
          "unknown-effect bodies", facts.get("bodies-with-unknown-effects", facts["status"]),
          "storage", storage.get("ssa-row-storage", storage["status"]),
          "dispatch", dict(Counter(s["kind"] for s in storage["dispatch"]))
          if storage["status"] == "ok" else storage["status"],
          "arithmetic total/inferred-number/proved/raw",
          (len(sites), sum(s["inferred"] == "number" for s in sites),
           sum(s["proved"] for s in sites), sum(s["raw"] for s in sites))
          if storage["status"] == "ok" else storage["status"],
          "local numbers", storage.get("local-numbers", {}).get("rows", 0),
          "indexed origins", indexed.get("sites-by-op", indexed["status"]),
          "guarded array candidates", sum(len(a.get("candidates", [])) for a in arrays),
          "array slot plans", sum("width" in a.get("slot-plan", {}) for a in arrays),
          "machine C frames", len(machine["frames"]) if "frames" in machine else machine["status"],
          "local C spans", len(machine["local-spans"]) if "local-spans" in machine else machine["status"],
          *captures,
          "import units", len(report["imports"]),
          "compile error" if entry.get("compile-error") else "", flush=True)


def panel(cli, directory, settings, analysis_only):
    env = {key: val for key, val in os.environ.items() if not key.startswith(("BENDER_", "WPO_", "JANET_"))}
    env.update(settings, BENDER_TOOLS=str(ROOT / "tools"))
    version = run_logged(cli, ["-v"], env, directory / "bender-version.log").strip()
    control = census(cli, directory / "control", CONTROL, env, analysis_only)
    check_control(control, analysis_only)
    refusal = census(cli, directory / "refusal", REFUSAL, env, True)
    check_control(refusal, True, refused=True)
    report = {"schema": 1, "bender-version": version, "bender-sha256": digest(cli.read_bytes()),
               "settings": settings, "control": control, "refusal": refusal, "applications": {}}
    if not analysis_only:
        positive = census(cli, directory / "local-control", LOCAL_CONTROL, env, False)
        enabled = settings["BENDER_WPO_AOT_LOCAL_NUMBERS"] == "1"
        observed = positive["machine-emission"]["local-spans"]
        guarded = positive["machine-emission"]["guarded-loop-spans"]
        if len(guarded) != int(enabled and settings["BENDER_WPO_LOOP_NUMBERS"] == "1"):
            raise ValueError(f"unexpected guarded arithmetic control spans: {guarded}")
        if sorted((s["name"], s["pc"]) for s in observed if s not in guarded) != (
                [("local-work", 4), ("local-work", 8)] if enabled else []):
            raise ValueError(f"unexpected local arithmetic control spans: {observed}")
        report["local-control"] = positive
    cases = [*(game_case(name) for name in GAME.t.CASES), *extended_cases()]
    if len(cases) != 14 or len({case.name for case in cases}) != len(cases):
        raise ValueError("expected nine Game and five extended cases")
    for case in cases:
        result = census(cli, directory / case.name, case.source, env, analysis_only)
        if case.name == "mandelbrot" and settings.get(CAPTURE_SWITCH) == "1":
            report["machine-captures-control"] = mandel_capture_control(
                cli, directory / "machine-captures-control", case.source, env)
            check_mandel_capture(result["machine-emission"],
                                 allow_refusal=settings["BENDER_WPO_MACHINE_I32"] == "1")
        report["applications"][case.name] = result
        print_case(case.name, result)
    (directory / "semantic-coverage.json").write_text(json.dumps(report, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="fresh directory for the JSON report, logs and emitted C")
    parser.add_argument("--analysis-only", action="store_true", help="skip the separate native C emitter")
    parser.add_argument("--local-numbers", action="store_true", help="enable local numbers in opaque frames")
    parser.add_argument("--loop-numbers", action="store_true", help="include loop equations and guarded nominations")
    parser.add_argument("--aot-local-numbers", action="store_true",
                        help="also emit and check local arithmetic spans (requires --local-numbers)")
    parser.add_argument("--machine-captures", action="store_true",
                        help="count guarded captured machine frames (requires native emission)")
    args = parser.parse_args()
    if args.loop_numbers and not args.local_numbers:
        parser.error("--loop-numbers requires --local-numbers")
    if args.aot_local_numbers and (args.analysis_only or not args.local_numbers):
        parser.error("--aot-local-numbers requires --local-numbers and native emission")
    if args.machine_captures and args.analysis_only:
        parser.error("--machine-captures requires native emission")
    settings = dict(SETTINGS, BENDER_WPO_LOOP_NUMBERS=str(int(args.loop_numbers)),
                    BENDER_WPO_LOCAL_NUMBERS=str(int(args.local_numbers)),
                    BENDER_WPO_AOT_LOCAL_NUMBERS=str(int(args.aot_local_numbers)))
    if args.machine_captures:
        settings[CAPTURE_SWITCH] = "1"
    cli = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve() / "bender"
    if args.out:
        directory = args.out.resolve()
        directory.mkdir(parents=True)
        panel(cli, directory, settings, args.analysis_only)
    else:
        with tempfile.TemporaryDirectory(dir=ROOT.parent) as scratch:
            panel(cli, Path(scratch), settings, args.analysis_only)


if __name__ == "__main__":
    main()
