#!/usr/bin/env python3
"""Capture small ARM64 application benchmarks. AI-authored by OpenAI GPT-6.2 Astra.

Run: python3 -B bench/bytecode-coverage/applications.py --out NEW_EXTERNAL_DIRECTORY
Requires a native-executor build of Bender, macOS ARM64, the command-line tools
for Clang/LLDB, and native SBCL.
The observations are single runs; process times include startup.
"""
import argparse
from collections import Counter
import csv
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import sys
import time

sys.dont_write_bytecode = True
from application_shapes import disassemble, lisp_listing, text_symbols

HERE = Path(__file__).resolve().parent
ROOT = Path(__file__).resolve().parents[2]
BENCH = ROOT / "bench"
GAME = BENCH / "benchmarksgame"
BENDER = ROOT / "build/bender"
CAPTURE_FILES = ("applications.py", "application_shapes.py", "application-bytecode.ben", "application-peers.tsv")
SBCL = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit", "--non-interactive"]
PANEL = {"fib": 16, "tak": 15, "binary-trees": 7, "hash-lookup": 64,
         "closures": 32, "symbols": 64, "sorting": 64, "matrix": 8}
LOOPS = ["reduction", "midpoint", "swap"]
CONTROLS = ("array-length/control", "array-length/loops", "join-length/control", "pair-count/control")
ENV = {k: v for k, v in os.environ.items()
       if not k.startswith(("BENDER_", "JANET_", "WPO_", "DYLD_", "SBCL_", "BENCH_"))}
ENV.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_TOOLS=str(ROOT / "tools"),
           CC="/usr/bin/clang", LC_ALL="C")


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def run(dst, label, argv, stdin=None, stdout_suffix=".stdout"):
    argv = list(map(str, argv))
    start = time.perf_counter()
    with (stdin or Path(os.devnull)).open("rb") as fin, (dst / (label + stdout_suffix)).open("wb") as fout, (
            dst / (label + ".stderr")).open("wb") as ferr:
        try:
            process = subprocess.run(argv, cwd=dst, env=ENV, stdin=fin, stdout=fout, stderr=ferr,
                                     timeout=120)
            rc = process.returncode
        except subprocess.TimeoutExpired:
            rc = "timeout"
    row = dict(argv=argv, cwd=str(dst), stdin=str(stdin) if stdin else None, status=rc,
               stdout=label + stdout_suffix, timeout_seconds=120, wall_s=time.perf_counter() - start)
    write_json(dst / (label + ".command.json"), row)
    if rc != 0:
        raise ValueError(f"{label}: status {rc}; see {dst.name}/{label}.stderr")
    return row


def capture(dst, label, argv):
    run(dst, label, argv, stdout_suffix=".log")
    return (dst / (label + ".log")).read_text()


def bytecode(dst, source):
    tsv = dst / "bytecode.tsv"
    run(dst, "analyze", [BENDER, "--no-jit", HERE / "application-bytecode.ben", source, tsv])
    defs = {}
    for row in tsv.read_text().splitlines():
        fid, name, pc, _, _, ins, _ = row.split("\t", 6)
        entry = defs.setdefault(fid, {"name": name, "pcs": 0, "opcodes": Counter()})
        if int(pc) != entry["pcs"]:
            raise ValueError(f"{name}: bytecode PC out of order")
        entry["pcs"] += 1
        entry["opcodes"][ins.strip("()[]").split()[0]] += 1
    if not defs:
        raise ValueError("no application bytecode")
    return defs


def aot(dst, source, arm):
    exe = dst / arm
    run(dst, arm + "-build", [BENDER, "build", source, "--production", "--backend", arm, "--no-jit",
                              "--no-pgo", "--no-incremental", "-o", exe])
    gen = dst / (arm + "-native")
    code = (gen / "native.c").read_text()
    kernels = (gen / "native-names.txt").read_text().splitlines()
    exported = set(kernels) | {s + "_wrapper" for s in kernels}
    linked = text_symbols(capture, dst, exe, arm)
    app_symbols = [s for s in linked if (s in exported or re.match(r"^(?:nx|nr\d|nf_|k_|native_init$|kwrap|native_k)", s))
                   and re.search(r"\b" + re.escape(s) + r"\s*\(", code)]
    if app_symbols:
        disassemble(capture, dst, exe, arm + "-linked", app_symbols)
    result = dict(executable_sha256=sha(exe), generated_c_sha256=sha(gen / "native.c"),
                  linked_symbols=app_symbols, listing=arm + "-linked.log" if app_symbols else None)
    if arm == "direct":
        builds = "".join((dst / ("direct-build." + stream)).read_text() for stream in ("stdout", "stderr"))
        match = re.search(r"direct AOT: (\d+) ARM64 object bodies", builds)
        if not match:
            raise ValueError("missing direct backend receipt")
        obj = gen / "native-arm64.o"
        bodies = [s for s in linked if re.fullmatch(r"nx_arm64_\d+_body", s)]
        if int(match[1]) != len(bodies) or bool(bodies) != obj.is_file():
            raise ValueError(f"direct build/object/linked symbol mismatch: {match[1]}, {bodies}")
        if bodies:
            disassemble(capture, dst, obj, "direct-object", bodies)
            disassemble(capture, dst, exe, "direct-bodies-linked", bodies)
        result.update(direct_bodies=bodies, direct_object_sha256=sha(obj) if bodies else None)
    return result


def lisp(dst, label, source, args, panel=False):
    pre = ["--eval", "(push :panel-declared *features*)"] if panel and label == "sbcl-declared" else []
    names, listing = lisp_listing(capture, dst, label, source, SBCL, pre, args, closure=panel)
    # Verify every named function (plus a closure where requested) has actual
    # instruction bytes from SBCL. A list of symbols or a FASL isn't a listing.
    sections = re.split(r"^; disassembly for ", listing, flags=re.M)[1:]
    proof = {}
    for body in sections:
        lines = re.findall(r"^;\s*[0-9A-F]+:\s+(?:L\d+:\s+)?[0-9A-F]{8}\s+[A-Z][A-Z0-9.]*\b", body, re.M)
        if not lines:
            raise ValueError(f"{label}: missing ARM64 instructions for {body.splitlines()[0]}")
        proof[body.splitlines()[0]] = len(lines)
    if len(proof) < len(names) + int(panel):
        raise ValueError(f"{label}: incomplete machine code listing")
    return {"functions": names, "source": str(source), "listing": label + ".log",
            "source_sha256": sha(source), "fasl": sha(dst / (label + ".fasl")),
            "listing_sha256": sha(dst / (label + ".log")), "instruction_lines": proof}


def cases():
    games = module("game_tuple_cases", GAME / "compare-tuples.py").CASES
    for source in sorted(GAME.glob("*.ben")):
        base = source.stem.removesuffix("-tvec")
        n, _, oracle = games[base]
        args = [str(n)] if n is not None else []
        yield dict(name=source.stem, kind="game", base=base, source=source, args=args,
                   stdin=GAME / "expected/input.1000.fa" if not args else None,
                   expected=(GAME / "expected" / oracle), c=GAME / "ports/c" / (base + ".c"),
                   peers={p: GAME / p / (base + ".lisp") for p in ("sbcl", "sbcl-best")})
    for name, kind, path, args in [
            ("lisp-panel", "panel", "spec-lisp-panel/panel", [str(x) for n in PANEL.values() for x in (n, 3)]),
            ("aot-loops", "loops", "aot-loops/loops", ["512", "64"]),
            *((p.replace("/", "-"), "control", p, ["257"]) for p in CONTROLS)]:
        source = (BENCH / path).with_suffix(".ben")
        peers = {"sbcl-declared": source.with_suffix(".lisp")}
        if kind in ("panel", "loops"):
            peers["sbcl-default"] = source.with_suffix(".lisp")
        yield dict(name=name, kind=kind, source=source, args=args, stdin=None, expected=None,
                   c=source.with_suffix(".c") if source.with_suffix(".c").exists() else None, peers=peers)


def normalize(data, case):
    if case["kind"] == "game":
        return data
    rows = []
    for line in data.decode("ascii").splitlines():
        fields = line.split(",")
        expected = {"panel": 4, "loops": 3, "control": 2}[case["kind"]]
        if len(fields) != expected:
            raise ValueError(f"invalid {case['kind']} output: {line}")
        elapsed = float(fields[-1])
        if not (math.isfinite(elapsed) and elapsed >= 0):
            raise ValueError(f"invalid timing: {line}")
        if case["kind"] == "loops" and not re.fullmatch("[0-9a-f]{16}", fields[1]):
            raise ValueError(f"invalid binary64 checksum: {line}")
        rows.append(fields[:-1])
    names = [row[0] for row in rows]
    if ((case["kind"] == "panel" and names != list(PANEL)) or
        (case["kind"] == "loops" and names != LOOPS) or
        (case["kind"] == "control" and (len(names) != 1 or not re.fullmatch(r"-?\d+(?:\.5)?", names[0])))):
        raise ValueError(f"unexpected checksum rows: {names}")
    return "".join(",".join(row) + "\n" for row in rows).encode()


def expected(case):
    if case["expected"]:
        return case["expected"].read_bytes(), str(case["expected"].relative_to(ROOT))
    if case["kind"] == "panel":
        reference = module("lisp_panel_reference", BENCH / "spec-lisp-panel/run.py").reference
        result = []
        for name, n in PANEL.items():
            values = [reference(name, n, seed) for seed in range(3)]
            result.append(f"{name},{values[0]},{sum(values)}\n")
        return "".join(result).encode(), "bench/spec-lisp-panel/run.py:reference"
    return None, "VM output at identical arguments; controls also check their own analytic checksums"


def benchmark(dst, case, report):
    src, args = case["source"], case["args"]
    dst.mkdir()
    report.update(source=str(src.relative_to(ROOT)), source_sha256=sha(src), args=args,
                  stdin=str(case["stdin"].relative_to(ROOT)) if case["stdin"] else None,
                  stdin_sha256=sha(case["stdin"]) if case["stdin"] else None,
                  builds={}, runs={}, problems={})

    def attempt(tag, action):
        try:
            return action()
        except (ValueError, OSError, RuntimeError, subprocess.SubprocessError) as exc:
            report["problems"][tag] = str(exc)
            return None

    defs = attempt("bytecode", lambda: bytecode(dst, src))
    report["definitions"] = defs
    commands = {"vm": [BENDER, "--no-jit", src, *args]}
    for arm in ("c", "direct"):
        receipt = attempt(arm, lambda: aot(dst, src, arm))
        if receipt:
            report["builds"][arm] = receipt
            commands[arm] = [dst / arm, *args]
    if case["c"]:
        def c_port():
            exe = dst / "c-port"
            run(dst, "c-port-build", [ENV["CC"], case["c"], "-O2", "-std=c11",
                                      "-fno-fast-math", "-ffp-contract=off", "-lm", "-o", exe])
            symbols = text_symbols(capture, dst, exe, "c-port")
            disassemble(capture, dst, exe, "c-port-linked", symbols)
            return dict(source=str(case["c"].relative_to(ROOT)), source_sha256=sha(case["c"]),
                        executable_sha256=sha(exe), linked_symbols=symbols, listing="c-port-linked.log")
        receipt = attempt("c-port", c_port)
        if receipt:
            report["builds"]["c-port"] = receipt
            commands["c-port"] = [dst / "c-port", *args]
    else:
        report["no_c_port"] = "No independent C port of this application in the repository."

    game = case["kind"] == "game"
    for label, source in case["peers"].items():
        if case["kind"] == "loops" and label == "sbcl-default":
            helper = module("sbcl_loop_policies", BENCH / "spec_lisp_loops.py")
            source = dst / "loops-default.lisp"
            source.write_text(helper.plain_source())
        receipt = attempt(label, lambda: lisp(dst, label, source, [] if game else args,
                                              panel=case["kind"] == "panel"))
        if receipt:
            report["builds"][label] = receipt
            fasl = dst / (label + ".fasl")
            commands[label] = ([*SBCL, "--load", fasl, "--eval", "(game-main " + " ".join(args) + ")"]
                               if game else [*SBCL[:-1], "--script", fasl, *args])

    baseline, report["oracle"] = expected(case)
    for arm, cmd in commands.items():
        if case["kind"] == "loops" and arm in ("vm", "c", "direct"):
            cmd = [*cmd, "time"]
        receipt = attempt(arm + "-run", lambda: run(dst, arm + "-run", cmd, stdin=case["stdin"]))
        if not receipt:
            continue
        path = dst / (arm + "-run.stdout")
        observed = attempt(arm + "-stdout", lambda: normalize(path.read_bytes(), case))
        if observed is None:
            continue
        if arm == "vm" and baseline is None:
            baseline = observed
        normalized = dst / (arm + "-result")
        normalized.write_bytes(observed)
        report["runs"][arm] = dict(wall_s=receipt["wall_s"], stdout_bytes=path.stat().st_size,
                                   stdout_sha256=sha(path), result_sha256=sha(normalized),
                                   result_agrees=baseline is not None and observed == baseline)
        if not game:
            report["runs"][arm]["reported_ms_in_row_order"] = [
                float(line.rsplit(",", 1)[1]) for line in path.read_text().splitlines()]
        if baseline is None or observed != baseline:
            report["problems"][arm + "-result"] = "missing or unequal oracle; inspect raw stdout and result"
    if baseline is not None and not game:
        report["checksum_rows"] = baseline.decode().splitlines()
    report["status"] = "partial" if report["problems"] else "matched"


def direct_trace(dst, symbol, row, name):
    exe = dst / "direct"
    if sha(exe) != row["builds"]["direct"]["executable_sha256"]:
        raise ValueError(f"{name}: direct executable changed")
    args = [*row["args"], *(["time"] if name == "aot-loops" else [])]
    launch = ["process", "launch", "-o", os.devnull]
    if row["stdin"]:
        launch.extend(["-i", str(ROOT / row["stdin"])])
    label = symbol + "-entry"
    run(dst, label, ["lldb", "--batch", "--no-lldbinit",
                     "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
                     "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false",
                     "-o", "breakpoint set -n " + symbol, "-o", shlex.join([*launch, "--", *args]),
                     "-o", "breakpoint list 1", exe])
    output = (dst / (label + ".stdout")).read_text()
    hit = "stop reason = breakpoint 1.1" in output
    if (f"name = '{symbol}', locations = 1, resolved = 1, hit count = {int(hit)}" not in output
            or (not hit and "exited with status = 0" not in output)):
        raise ValueError(f"{name}/{label}: unresolved breakpoint or unobserved exit")
    return "entered" if hit else "no hit before normal exit"


def peer_map():
    peers = {}
    for line in (HERE / "application-peers.tsv").read_text().splitlines():
        if line.startswith("["):
            group = line.strip("[]")
        elif line and not line.startswith("#"):
            name, c, lisp, note = line.split("\t")
            peers[group, name] = c, lisp, note
    return peers


def join_peers(group, fn, row, peers):
    c, lisp, note = peers.get((group, fn), (None, None, None))
    if c is None:
        # The smaller length/array controls postdate the original peer map.
        c_symbols = row["builds"].get("c-port", {}).get("linked_symbols", [])
        c = fn.replace("-", "_")
        c = c if c in c_symbols else "main"
        lisp = {"thunk": "main", "short-fn": "parse-count", "time-batch": "main"}.get(fn, fn)
        if fn == "batch" and group != "array-length-loops":
            lisp = "run-batch"
        note = "Control's C batch, checks and timing may be in main; storage and GC differ."
    def available(names, actual):
        return ",".join(x for x in names.split(",") if x in actual) or "no identified separate peer"
    edges = {}
    for policy, build in row["builds"].items():
        if policy.startswith("sbcl"):
            symbols = lisp.split("/")[-1 if policy == "sbcl-best" else 0]
            edges[policy] = available(symbols, build["functions"])
    return available(c, row["builds"].get("c-port", {}).get("linked_symbols", [])), edges, note


def linked_symbols(build, ident, name):
    # ID-bearing region and helper names follow the pinned audit's symbol map;
    # shared runtime helpers have no unique source function attribution.
    owner = re.compile(rf"(?:\bnr|(?:^|_)nx_|^nf_|^nxpr_(?:fold|tree)_|^nx_hb_|^nx_wpo_unboxed_|^nx_arm64_){ident}(?:_|$)")
    return ",".join(s for s in build.get("linked_symbols", [])
                    if owner.search(s) or s in (name, name + "_wrapper")) or "no separate symbol identified"


def inspect(out):
    """Index an existing capture and replay its selected direct bodies under LLDB."""
    report = json.loads((out / "report.json").read_text())
    source_revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    if report["revision"] != source_revision:
        raise ValueError("compare against the original source revision")
    modes = (ROOT / "src/core/asm.c").read_text().split("bender_ops[] = {", 1)[1].split("};", 1)[0]
    registry = set(re.findall(r'\{"(\w+)", JOP_', modes))
    peers = peer_map()
    histogram, traces, holes = Counter(), {}, {}
    listing_count = fasls = 0
    rows = []
    for name, result in report["programs"].items():
        dst = out / name
        sources = result["definitions"] or {}
        group = {"lisp-panel": "panel", "aot-loops": "loops"}.get(name, name.removesuffix("-tvec"))
        for arm, build in result["builds"].items():
            if arm.startswith("sbcl"):
                if sha(dst / build["listing"]) != build["listing_sha256"] or sha(dst / (arm + ".fasl")) != build["fasl"]:
                    raise ValueError(f"{name}: SBCL listing or FASL changed")
                listing_count += len(build["instruction_lines"])
                fasls += 1
        direct = result["builds"].get("direct", {}).get("direct_bodies", [])
        for ident, fn in sources.items():
            opname = fn["name"]
            histogram.update(fn["opcodes"])
            c, lisp, note = join_peers(group, opname, result, peers)
            sym = f"nx_arm64_{ident}_body"
            route = "no linked direct body"
            if sym in direct:
                try:
                    route = direct_trace(dst, sym, result, name)
                except (OSError, ValueError, subprocess.SubprocessError) as exc:
                    route = "debugger unavailable: " + str(exc)
                traces[f"{name}/{opname}"] = {"symbol": sym, "result": route}
            generated = [linked_symbols(result["builds"].get(arm, {}), ident, opname) for arm in ("c", "direct")]
            rows.append((name, ident, opname, fn["pcs"], ",".join(sorted(fn["opcodes"])), *generated, route, c,
                         "; ".join(f"{policy}: {edge}" for policy, edge in lisp.items()), note))
        if result["problems"]:
            holes[name] = result["problems"]
    if histogram.keys() - registry:
        raise ValueError("unknown mnemonic in bytecode capture")
    with (out / "functions.tsv").open("w", newline="") as f:
        writer = csv.writer(f, delimiter="\t", lineterminator="\n")
        writer.writerow(("program", "id", "definition", "static PCs", "static opcodes", "linked Bender C symbols",
                         "linked Bender direct symbols", "direct-body entry", "linked C port body/caller",
                         "SBCL function/caller", "boundary"))
        writer.writerows(rows)
    coverage = dict(revision=report["revision"], inspection_driver_sha256=sha(Path(__file__)),
                    programs=len(report["programs"]), matched_process_runs=sum(
                        r["result_agrees"] for p in report["programs"].values() for r in p["runs"].values()),
                    compiled_fasls=fasls, sbcl_function_listings=listing_count, bender_definitions=len(rows),
                    bytecode_pcs=sum(histogram.values()), distinct_static_ops=len(histogram), registry=len(registry),
                    static_opcode_counts=dict(sorted(histogram.items())), absent_opcodes=sorted(registry - histogram.keys()),
                    direct_body_traces=traces, problems=holes, scope=report["coverage"],
                    no_independent_c_port=[n for n, p in report["programs"].items() if p.get("no_c_port")])
    write_json(out / "coverage.json", coverage)
    return coverage


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", type=Path, help="new output directory outside the checkout")
    mode.add_argument("--inspect", type=Path, help="index/replay an existing capture from this revision")
    parser.add_argument("--only", nargs="+", help="select named source programs")
    args = parser.parse_args()
    out = (args.out or args.inspect).resolve()
    if out == ROOT or ROOT in out.parents:
        parser.error("choose a directory outside the checkout")
    if (platform.system(), platform.machine()) != ("Darwin", "arm64"):
        parser.error("the linked-symbol audit expects macOS arm64")
    if args.inspect:
        if args.only:
            parser.error("--only selects new captures; inspection indexes the supplied capture")
        inspect(out)
        return 0
    if out.exists():
        parser.error("choose a new directory for the capture")
    sys.path.insert(0, str(BENCH))
    programs = list(cases())
    if args.only:
        missing = set(args.only) - {c["name"] for c in programs}
        if missing:
            parser.error(f"unknown source program(s): {sorted(missing)}")
        programs = [c for c in programs if c["name"] in args.only]
    out.mkdir(parents=True)
    version = lambda *cmd: subprocess.check_output(cmd, cwd=ROOT, env=ENV, text=True).splitlines()[0]
    if "ARM64" not in version(*SBCL, "--eval", "(princ (machine-type))").upper():
        parser.error("native ARM64 SBCL required")
    report = dict(revision=version("git", "rev-parse", "HEAD"), bender=version(BENDER, "-v"),
                  bender_sha256=sha(BENDER), clang=version(ENV["CC"], "--version"),
                  sbcl=version("sbcl", "--version"), platform=platform.platform(),
                  capture_files_sha256={name: sha(HERE / name) for name in CAPTURE_FILES},
                  cwd=str(ROOT), runner_sha256=sha(Path(__file__)), programs={},
                  coverage="Whole applications at small inputs. Bytecode PCs and linked bodies are static; "
                           "matching stdout does not imply execution of every instruction or comparable timings.",
                  normalization="Games: exact bytes including PBM and line endings. Other arms: remove only "
                                "the validated final CSV milliseconds field, preserving warm and batch results.",
                  peer_notes="See application-peers.tsv beside the driver for the game and panel function mapping. "
                             "Typed vectors use the same game problem and oracle, not identical storage. "
                             "Tree allocation, FASTA buffering, k-mer keying, regex engines and GC differ. "
                             "Independent C ports are distinct from Bender's C AOT backend.",
                   scope_limits=["Layout variants in bench/aot-loops are captured separately by numeric.py.",
                                "Only single-threaded application peers and their named functions are captured."])
    for case in programs:
        name = case["name"]
        row = report["programs"][name] = {}
        benchmark(out / name, case, row)
        write_json(out / "report.json", report)
        print(name, row["status"], ", ".join(row["problems"]), flush=True)
    inspect(out)
    return int(any(r["problems"] for r in report["programs"].values()))


if __name__ == "__main__":
    sys.exit(main())
