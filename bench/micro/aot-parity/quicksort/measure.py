"""AI-authored seeded quicksort attribution. Diagnostic only; never a suite score."""
import argparse
from collections import Counter
import csv
import hashlib
from itertools import permutations
import json
import os
from pathlib import Path
import platform
import re
import shlex
from statistics import median
import struct
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
PARITY = HERE.parent
sys.path[:0] = [str(PARITY), str(PARITY / "self-call")]
from panel_build import LINK_FLAGS, SETTINGS, SUITE, replace_once, sha
from timing import counter_free


def sources():
    text = SUITE.read_text()
    start = text.index("(defn qsort! ")
    split = text.index("(defn sortperf [n]", start)
    wrapper = text[split:text.index("# -----", split)]
    prep = replace_once(wrapper, "(defn sortperf [n]", "(defn fill-input [n]")
    prep = replace_once(prep, "  (qsort! a 0 (- n 1))\n  (a (brshift n 1)))", "  a)")
    return text[start:split] + wrapper + prep + (HERE / "driver.ben").read_text()


def census(lines, kind):
    rows = [r for r in csv.reader(lines.splitlines()) if r[1] == kind]
    (tag, _, frames), *pcs = rows
    assert tag == "frames"
    frames = int(frames)
    ins = [r[3].split() for r in pcs]
    # The roles below are tied to original PCs. Refuse a changed instruction
    # layout instead of applying historical labels to the next compiler.
    ops = "lds movn movn movn movn lt jmpno add srim call1 lte jmpno call1 lt jmpno addim jmp call1 gt jmpno subim jmp lte jmpno call1 call1 put put addim subim jmp lt jmpno push3 call movn movn jmp ret"
    assert [i[0] for i in ins] == ops.split()
    assert all(i[2] == "0" for i in ins if i[0] == "call1")  # calls on the array
    assert all(i[1] == "0" for i in ins if i[0] == "put")
    assert ins[33:35] == [["push3", "0", "4", "7"], ["call", "11", "3"]]
    assert all(r[:3] == ["pc", kind, str(pc)] for pc, r in enumerate(pcs))
    counts = [frames] + [0] * (len(ins) - 1)
    backedges = {}
    for pc, i in enumerate(ins):
        fall, taken = map(int, pcs[pc][4:6])
        if i[0] in ("jmpno", "jmp"):
            dest = pc + int(i[-1])
            assert 0 <= dest < len(ins)
            counts[dest] += taken
            if dest <= pc:
                backedges[str(pc)] = taken
        else:
            assert (fall, taken) == (0, 0)
    # Taken edges (including backedges) are now fully accounted for. Propagate
    # the remaining straight-line flow and check conservation at each branch.
    for pc, i in enumerate(ins):
        n = counts[pc]
        if i[0] in ("jmpno", "jmp"):
            fall, taken = map(int, pcs[pc][4:6])
            assert n == fall + taken and (i[0] != "jmp" or fall == 0)
            counts[pc + 1] += fall
        elif i[0] != "ret":
            counts[pc + 1] += n
    assert counts[33] == counts[34] == frames - 1 and counts[38] == frames
    assert pcs[34][6:] == ["qsort!", str(frames - 1)]
    assert counts[26] == counts[27]
    return dict(frames=frames, recursive_edges=counts[34], push3=counts[33],
                returns=counts[38], partitions=counts[9],
                pivot_comparisons=counts[13] + counts[18],
                all_comparisons=sum(n for n, i in zip(counts, ins) if i[0] in ("lt", "lte", "gt")),
                array_reads=sum(n for n, i in zip(counts, ins) if i[0] == "call1"),
                swaps=counts[26], array_stores=counts[26] + counts[27],
                taken_backedges=backedges, committed_by_pc=counts)


def stack_summary(report):
    graph = report.read_text().split("Call graph:\n", 1)[1].split("\n\n", 1)[0]
    nodes = []
    parents = []
    active = False
    for line in graph.splitlines():
        thread = re.match(r"^    (\d+) Thread_", line)
        if thread:
            active = "com.apple.main-thread" in line
            if active:
                total = int(thread[1])
                parents = []
            continue
        if not active:
            continue
        row = re.fullmatch(r"([ +!:|]*)(\d+) (.+?)  \(in .+?\)(.*)", line)
        if not row:
            raise ValueError(f"unrecognized sample(1) frame: {line}")
        depth = len(row[1])
        while parents and parents[-1][0] >= depth:
            parents.pop()
        count = int(row[2])
        if parents:
            nodes[parents[-1][1]][0] -= count
        parents.append((depth, len(nodes)))
        loc = re.search(r"  ([\w.]+:\d+)$", row[4])
        nodes.append([count, row[3], loc[1] if loc else "unknown"])
    symbols, locations = Counter(), Counter()
    for n, name, loc in nodes:
        assert n >= 0
        if n:
            symbols[name] += n
            if name == "run_vm":
                locations[loc] += n
    assert total == sum(symbols.values()) and symbols["run_vm"] == sum(locations.values())
    return dict(main_thread_wall_samples=total, exclusive_symbols=dict(symbols.most_common()),
                exclusive_run_vm_lines=dict(locations.most_common()), raw_sha256=sha(report))


def sample_in_place(binary, env, out, expected):
    # sample(1) takes wall-clock stacks. Keep the sample window inside the
    # prefilled loop; do not treat its durations as benchmark timings.
    report = out / "stacks.txt"
    with subprocess.Popen([binary], env={**env, "SORT_PHASE": "sample-in-place"},
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as proc:
        assert proc.stdout.readline().strip() == "prefilled"
        subprocess.run(["/usr/bin/sample", str(proc.pid), "2", "1", "-file", report],
                       check=True, capture_output=True, timeout=25)
        stdout, stderr = proc.communicate(timeout=30)
        assert proc.returncode == 0 and float(stdout) == expected, stderr
    return stack_summary(report)


def measure(runtime, out, sample):
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "SORT_"))}
    env.update(SETTINGS, BENDER_TOOLS=str(runtime / "tools"))
    build_ms = {}

    def run(cmd, log=None, **extra):
        begin = time.perf_counter_ns()
        p = subprocess.run(cmd, cwd=runtime, env={**env, **extra}, capture_output=True,
                           text=True, timeout=240)
        ms = (time.perf_counter_ns() - begin) / 1e6
        if log:
            (out / f"{log}.log").write_text(p.stdout + p.stderr)
        if p.returncode:
            raise RuntimeError(f"{cmd[0]}: {p.returncode}\n{p.stderr[-2500:]}")
        return p.stdout, ms

    vm = runtime / "build/bender"
    prefix = sources()
    profile = out / "census.ben"
    profile.write_text(prefix + (HERE / "census.ben").read_text())
    vectors = {}
    kinds = ("uniform", "duplicates")
    expected = json.loads((PARITY / "vector-check.json").read_text())["sha256"]

    def check(folder):
        digests = {}
        for kind in kinds:
            inp, result = [(folder / f"{kind}.{ext}").read_bytes() for ext in ("input", "sorted")]
            assert len(inp) == len(result) == 5000 * 8
            sorted_bytes = struct.pack("<5000d", *sorted(struct.unpack("<5000d", inp)))
            assert result == sorted_bytes, kind
            for ext, raw in (("input", inp), ("sorted", result)):
                key = f"{kind}.{ext}"
                digests[key] = hashlib.sha256(raw).hexdigest()
                assert digests[key] == expected[key], key
        return digests

    for name in ("vm", "aot"):
        (out / name).mkdir()
    text, _ = run([vm, profile], log="census", SORT_CHECK=str(out / "vm"), BENDER_NATIVE_EXECUTORS="0")
    events = {k: census(text, k) for k in kinds}
    vectors["vm"] = check(out / "vm")

    # A separate image: no debug/profile calls or census code in the binary.
    # Keep the same wrapper and VM quicksort body as the suite; remove telemetry
    # in both the runtime and generated executors, retaining the original polls.
    amalg = runtime / "build/c/bender.c"
    src, image, native_dir = out / "sort.ben", out / "sort.c", out / "sort-native"
    src.write_text(prefix + (HERE / "timing.ben").read_text())
    _, build_ms["emit"] = run([vm, "--aot", src, "--native", "--no-auto-pgo", "-c",
                               "-o", out / "sort"], log="emit")
    manifest = (native_dir / "native-executors.txt").read_text()
    executors = [line.split(" ", 1)[1] for line in manifest.splitlines()]
    assert "sortperf" in executors and "fill-input" in executors and "qsort!" not in executors, executors
    cc = shlex.split(os.environ.get("CC", "cc"))
    runtime_c, obj, binary = out / "runtime.c", out / "runtime.o", out / "sort"
    runtime_c.write_text(counter_free(amalg.read_text()))
    flags = ["-DBENDER_NATIVE_TELEMETRY=0", "-std=c99", "-g", "-Ibuild", "-Isrc/include", "-Isrc/conf"]
    _, build_ms["compile_runtime"] = run(
        [*cc, *flags, "-O2", "-fPIC", "-fvisibility=hidden", "-DBENDER_NATIVE_EXECUTORS",
         "-c", runtime_c, "-o", obj], log="compile")
    _, build_ms["compile_image_and_link"] = run(
        [*cc, *flags, *LINK_FLAGS, image, native_dir / "native.c", obj, "-lm", "-ldl", "-lpthread",
         "-o", binary], log="link")
    run([binary], log="verify", SORT_PHASE="check", SORT_CHECK=str(out / "aot"))
    vectors["aot"] = check(out / "aot")
    assert vectors["aot"] == vectors["vm"]
    middle = {ext: struct.unpack_from("<d", (out / f"aot/uniform.{ext}").read_bytes(), 2500 * 8)[0]
              for ext in ("input", "sorted")}
    startup = [run([binary], SORT_PHASE="startup")[1] for _ in range(6)]
    blocks = []
    phases = ("fill", "sort", "full")
    for order in permutations(phases):
        samples = {}
        for phase in order:
            text, ms = run([binary], SORT_PHASE=phase)
            times = []
            for ns, v in csv.reader(text.splitlines()):
                assert float(v) == middle["input" if phase == "fill" else "sorted"] and int(ns) > 0
                times.append(int(ns))
            assert len(times) == 9
            samples[phase] = dict(sample_ns=times, process_ms=ms)
        blocks.append(dict(order=order, samples=samples))
    summary = {phase: median(median(b["samples"][phase]["sample_ns"]) for b in blocks) / 1e6
               for phase in phases}
    raw = out / "blocks.json"
    raw.write_text(json.dumps(blocks, indent=2) + "\n")
    stacks = sample_in_place(binary, env, out, middle["sorted"]) if sample else None
    return dict(authorship="AI-authored Bender attribution; unscored", stacks=stacks,
                runtime_revision=run(["git", "rev-parse", "HEAD"])[0].strip(),
                host=platform.platform(), compiler=run([*cc, "--version"])[0].splitlines()[0],
                sha256={p.name: sha(p) for p in (SUITE, amalg, runtime_c, profile, src, binary, raw)},
                sort_body="VM", native_wrappers=["sortperf", "fill-input"],
                seed=1776, elements=5000, vectors=vectors["aot"], census=events,
                warm_ms=summary, samples_per_process=9, warmups_per_process=1, blocks=len(blocks),
                block_medians_ms={p: [median(b["samples"][p]["sample_ns"]) / 1e6 for b in blocks]
                                  for p in phases},
                median_process_ms={p: median(b["samples"][p]["process_ms"] for b in blocks) for p in phases},
                startup_load_exit_ms=median(startup), offline_build_ms=build_ms)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="new scratch directory")
    parser.add_argument("--runtime", type=Path, default=PARITY.parents[2])
    parser.add_argument("--sample", action="store_true", help="sample prefilled sorts on macOS after timing")
    args = parser.parse_args()
    out = args.directory.resolve()
    result = measure(args.runtime.resolve(), out, args.sample)
    (out / "receipt.json").write_text(json.dumps(result, indent=2) + "\n")
    print(out / "receipt.json", result["warm_ms"])
