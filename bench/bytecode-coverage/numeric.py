"""Same-input numeric benchmark checks and linked listings on Apple Silicon.

AI-authored by OpenAI GPT-6.3 Astra. Excludes compiler and debugger timings.
"""
import argparse
import json
from pathlib import Path
import re
from statistics import median
import subprocess
from time import perf_counter_ns
from unittest.mock import patch

import applications as app
from application_shapes import disassemble


PASSES = {"BENDER_WPO_MACHINE_" + k: "1" for k in ("RANGES", "EDGE_FACTS", "RECOVERY_COPIES")}
ARMS = {"c": {}, "direct": {}, "math": PASSES, "double": {**PASSES, "BENDER_WPO_MACHINE_DOUBLE": "1"}}
LOOPS = app.BENCH / "aot-loops"
PEER = app.HERE / "numeric-peers.lisp"
LAYOUT = [(0, 1), (1, 17), (3, 17), (4, 17), (5, 17), (11, 17), (8, 65536), (512, 1024)]


def cases(out):
    yield "grid", app.BENCH / "cross-runtime/num-kernel.ben", "mandel-iter", "mandel-iter", [
        (1,), (32,), (127,), (400,)]
    yield "cpu", app.BENCH / "runtime-m2/cpu.ben", "run", "cpu-run", [(100000000,)]
    fixed = LOOPS / "layout.ben"
    _, marker, harness = fixed.read_text().partition("(defn batch ")
    if not marker:
        raise ValueError("layout batch driver missing")
    for variant in ("fixed", "indexed", "nested"):
        name = "layout-" + variant
        source = fixed
        if variant != "fixed":
            source = out / (name + "-driver.ben")
            source.write_text((LOOPS / (name + ".ben")).read_text() + "\n" + marker + harness)
        yield name, source, "layout-pair", name, LAYOUT


def compare(dst, name, source, kernel, peer, inputs):
    layout = name.startswith("layout-")
    flags = [] if name == "layout-fixed" else ["-DLAYOUT_INDEXED"]
    if name == "layout-nested":
        flags.append("-DLAYOUT_NESTED")
    c = LOOPS / "layout.c" if layout else PEER.with_suffix(".c")
    clang = dst / "clang"
    app.run(dst, "compile", ["clang", "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off",
                             *(flags if layout else []), c, "-o", clang])
    disassemble(app.capture, dst, clang, "clang", ["layout_pair" if layout else peer.replace("-", "_")])
    fasl = dst.parent / "numeric.fasl"
    sbcl = [*app.SBCL, "--load", fasl]
    listing = app.capture(dst, "sbcl", [*sbcl, "--eval", f"(disassemble (function {peer}))"])
    size = re.search(r"; Size: (\d+) bytes", listing)
    if not size or f"; disassembly for {peer.upper()}" not in listing:
        raise ValueError(f"{name}: missing SBCL listing")
    definitions = app.bytecode(dst, source)
    ident, = [k for k, d in definitions.items() if d["name"] == kernel]
    result = dict(source=str(source), sha256=app.sha(source), kernel=kernel, bytecode=definitions[ident],
                  sbcl=peer, sbcl_bytes=int(size[1]), builds={}, comparisons=[])
    for arm, settings in ARMS.items():
        folder = dst / arm
        folder.mkdir()
        mode = "c" if arm == "c" else "direct"
        with patch.dict(app.ENV, settings):
            build = app.aot(folder, source, mode)
        result["builds"][arm] = build
        if mode == "direct" and build["direct_bodies"]:
            words = []
            for stage, target in (("object", folder / "direct-native/native-arm64.o"), ("image", folder / mode)):
                text = app.capture(folder, stage, ["objdump", "-d", "--disassemble-symbols=" +
                                   ",".join("_" + sym for sym in build["direct_bodies"]), target])
                words.append(re.findall(r"^\s*[a-f0-9]+:\s+([a-f0-9]{8})\s+", text, re.M))
            if not words[0] or words[0] != words[1]:
                raise ValueError(f"{name}/{arm}: object and linked instructions differ")
            build["direct_bytes"] = 4 * len(words[0])
            trace = dict(builds={"direct": build}, args=list(map(str, inputs[-1])), stdin=None)
            build["entry"] = {sym: app.direct_trace(folder, sym, trace, name) for sym in build["direct_bodies"]}
    for i, values in enumerate(inputs):
        args = list(map(str, values))
        expr = (f"(layout-batch (function {peer}) {' '.join(args)})" if layout else
                f'(format t "~d~%" ({"grid" if name == "grid" else peer} {args[0]}))')
        argv = [] if name == "cpu" else args
        commands = {"vm": [app.BENDER, "--no-jit", source, *argv],
                    "sbcl": [*sbcl, "--eval", expr],
                    "clang": [clang, *([] if layout else [name]), *args]}
        for arm in ARMS:
            commands[arm] = [dst / arm / ("c" if arm == "c" else "direct"), *argv]
        checked = {}
        for arm, command in commands.items():
            text = app.capture(dst, f"{i}-{arm}", command).strip()
            if layout:
                value = text.split(",")[0].lower()
                pattern = r"[0-9a-f]{16}"
            else:
                value = text if arm in ("clang", "sbcl") else (
                    text.removeprefix(f"n={args[0]} checksum=") if name == "grid" else text.split()[-1])
                pattern = r"\d+"
            if not re.fullmatch(pattern, value):
                raise ValueError((name, arm, text))
            checked[arm] = value
        if len(set(checked.values())) != 1:
            raise ValueError((name, values, checked))
        result["comparisons"].append(dict(input=values, outputs=checked))
    return result


def time_grid(out):
    """Compare the same complete program, including launch and output, in alternating order."""
    result = json.loads((out / "results.json").read_text())
    row = result["cases"]["grid"]
    if result["arms"] != ARMS or row["comparisons"][-1]["input"] != [400]:
        raise ValueError("unexpected policies or benchmark size")
    executables = {}
    for arm in ("math", "double"):
        build = row["builds"][arm]
        path = out / "grid" / arm / "direct"
        if app.sha(path) != build["executable_sha256"] or list(build["entry"].values()) != ["entered"]:
            raise ValueError(f"{arm}: missing authenticated executable or direct entry")
        executables[arm] = path
    if row["builds"]["double"]["direct_bytes"] >= row["builds"]["math"]["direct_bytes"]:
        raise ValueError("expected a smaller grid kernel")
    records = []
    for i in range(26):
        times = {}
        for arm in list(executables)[::(-1 if i % 2 else 1)]:
            start = perf_counter_ns()
            raw = subprocess.check_output([executables[arm], "400"], env=app.ENV, cwd=out,
                                          stdin=subprocess.DEVNULL, timeout=60)
            times[arm] = (perf_counter_ns() - start) / 1e6
            if raw != b"n=400 checksum=837095\n":
                raise ValueError((arm, raw))
        records.append(times)
    blocks = records[2:]
    summary = dict(medians_ms={arm: median(b[arm] for b in blocks) for arm in executables},
                   wins=sum(b["double"] < b["math"] for b in blocks), pairs=len(blocks),
                   scope="whole process including startup, n=400, JIT and PGO off")
    with (out / "grid-times.json").open("x") as stream:
        json.dump(dict(summary=summary, warmups=records[:2], blocks=blocks), stream, indent=2)
    print(summary)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--time-grid", action="store_true", help="time a completed capture separately")
    args = parser.parse_args()
    out = args.out.resolve()
    app.ENV.update(XDG_CACHE_HOME=str(out / "cache"), BENDER_NUM_THREADS="1")
    if args.time_grid:
        return time_grid(out)
    out.mkdir(parents=True, exist_ok=False)
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=app.ROOT, text=True).strip()
    version = app.capture(out, "version", [app.BENDER, "-v"]).strip()
    if revision[:9] not in version:
        raise ValueError("rebuild the current Bender revision")
    report = dict(revision=revision, version=version, arms=ARMS, peer_sha256=app.sha(PEER), cases={})
    fasl = json.dumps(str(out / "numeric.fasl"))
    app.run(out, "compile-peer", [*app.SBCL, "--eval",
            f'(assert (not (nth-value 2 (compile-file {json.dumps(str(PEER))} :output-file {fasl}))))'])
    for name, source, kernel, peer, inputs in cases(out):
        dst = out / name
        dst.mkdir()
        row = compare(dst, name, source, kernel, peer, inputs)
        report["cases"][name] = row
        app.write_json(out / "results.json", report)
        print(name, len(inputs), "matched inputs;", {k: v.get("direct_bytes", 0)
                                                    for k, v in row["builds"].items()}, flush=True)


if __name__ == "__main__":
    main()
