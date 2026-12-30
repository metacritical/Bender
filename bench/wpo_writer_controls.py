"""Measure two independent signed-writer controls. AI-authored by OpenAI GPT-6.2 Sol Fast.

Requires a clean checkout, a matching macOS Arm64 Bender build with i32
forwarding, and Clang (selected by CC).
After a clean rebuild with NATIVE_EXECUTORS=1, run:
    make NATIVE_EXECUTORS=1 bench-wpo-writer-controls ARGS="--out /absolute/new/capture"
Each sample includes process startup. Adjust --rounds for the host and reuse
the recorded round count for repeat captures.
"""

import argparse
import csv
import json
import math
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import time

import wpo_array_write as write
from wpo_array_length import check_compile, probe_command
from wpo_array_transfer import TOOLCHAIN, toolchain_hashes
from wpo_pair_count import record_compiler, resolve_compiler
from wpo_pair_report import require
from wpo_spec_layout import AOT_FLAGS, REGISTRATION, ROOT, TIMEOUT, sha256


SOURCE = Path(__file__).with_suffix(".ben")
ARMS = ("wpo", "exact", "entry", "forward")
WORKLOADS = {"sum": ("repeat-sum", "copy-and-sum"),
             "taper": ("repeat-taper", "copy-and-taper")}
FORWARD = b"/* WPO forward signed PUSH2 */"
PROBE_ROW = re.compile(rb"wpo-unboxed (length|write|i32|forward)=([1-9][0-9]*)\n")


def oracle(workload, rounds):
    if workload == "sum":
        destination = [3 * i - 47 for i in range(24)]
        result = sum(destination)
    else:
        destination = [61 - 6 * i for i in range(32)]
        result = destination[0] - destination[-1]
    return "".join(f"{value}\n" for value in (rounds * result, *destination)).encode()


def build_settings(arm):
    canonical = {"wpo": "off", "exact": "on", "entry": write.I32_ENTRY, "forward": write.I32_ENTRY}
    settings = write.build_settings(canonical[arm], write.I32_ENTRY)
    if arm == "forward":
        settings["BENDER_WPO_I32_FORWARD"] = "1"
    return settings


def check_markers(arm, generated):
    native = (generated / "native.c").read_bytes()
    ids = {}
    for line in (generated / "native-executors.txt").read_bytes().splitlines():
        ident, name = line.split(b" ", 1)
        ids.setdefault(name.decode(), []).append(ident)
    sites = {}
    for workload, (caller, writer) in WORKLOADS.items():
        label = f"{arm}/{workload}"
        for name in (caller, writer):
            require(len(ids.get(name, [])) == 1, f"{label}: expected one native executor for {name}")
        caller_symbol = b"nx_" + ids[caller][0]
        writer_symbol = b"nx_wpo_unboxed_" + ids[writer][0]
        _, start, body = native.partition(b"static BenderNativeStep " + caller_symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + caller_symbol + b"_code =")
        require(start and end, f"{label}: missing generated caller")
        _, _, helper = native.partition(b"static int " + writer_symbol + b"(")
        helper = helper.partition(b"\n}")[0]
        counts = {
            "signed": body.count(write.I32_MARKER),
            "full_write": helper.count(write.FULL_WRITE_MARKER),
            "exact": body.count(write.I32_EXACT_MARKER),
            "entry": body.count(write.I32_ENTRY_MARKER),
            "forward": body.count(FORWARD),
        }
        signed = int(arm != "wpo")
        entry = int(arm in ("entry", "forward"))
        forward = int(arm == "forward")
        require(counts == dict(signed=signed, full_write=signed, exact=signed, entry=entry, forward=forward)
                and body.count(write.SHARED_MARKER) == signed
                and write.I32_BOUNDS_MARKER not in helper
                and body.count(writer_symbol + b"(") == signed + forward
                and len(write.I32_ENTRY_GATE.findall(body)) == entry + forward,
                f"{label}: wrong signed writer emission: {counts}")
        sites[workload] = counts
    return sites


def check_stderr(stderr, label, arm, probe, rounds):
    lines = stderr.splitlines(keepends=True)
    if lines and re.fullmatch(REGISTRATION, lines[0]) and arm != "vm":
        lines.pop(0)
    counts = dict(length=0, write=0, i32=0, forward=0)
    for line in lines:
        require(probe, f"{label}: unexpected non-probe stderr: {line!r}")
        match = PROBE_ROW.fullmatch(line)
        if not match:
            require(any(row.fullmatch(line) for row in write.OTHER_PROBES),
                    f"{label}: unexpected probe stderr: {line!r}")
            continue
        name = match[1].decode()
        require(not counts[name], f"{label}: duplicate {name} counter")
        counts[name] = int(match[2])
    if probe:
        commits = counts["write"]
        require(commits == counts["i32"] and commits <= min(counts["length"], rounds)
                and bool(commits) == (arm != "wpo")
                and counts["forward"] <= commits and bool(counts["forward"]) == (arm == "forward"),
                f"{label}: wrong signed writer commits: {counts}")
    return counts


def block_orders():
    # Each arm runs in each position twice per workload; alternate which
    # workload runs first and reverse the arm order in the second block of a pair.
    workloads = tuple(WORKLOADS)
    for offset in range(len(ARMS)):
        arms = tuple(ARMS[(offset + step) % len(ARMS)] for step in (0, 1, 3, 2))
        yield [(workload, arm) for workload in workloads for arm in arms]
        yield [(workload, arm) for workload in reversed(workloads) for arm in reversed(arms)]


def measure(out, rounds):
    def revision():
        def git(*args):
            return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()

        require(not git("status", "--porcelain"), "use a clean checkout for measurement")
        return git("rev-parse", "HEAD")

    require(not out.is_relative_to(ROOT), "use a fresh capture directory outside the checkout")
    rev = revision()
    runtime = toolchain_hashes()
    cc = resolve_compiler(os.environ.get("CC", "clang"))
    bender = str(ROOT / "build/bender")
    settings = write.common_settings(ROOT, out, cc)
    settings.update(BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0")
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_", "CCC_"))}
    env.update(settings)
    out.mkdir(parents=True)
    (out / "cache").mkdir()
    (out / SOURCE.name).write_bytes(SOURCE.read_bytes())
    record_compiler(out / "record-cc", cc)

    def run(argv, label, overrides=None):
        start = time.perf_counter_ns()
        result = subprocess.run(argv, cwd=out, env={**env, **(overrides or {})},
                                stdin=subprocess.DEVNULL, capture_output=True, timeout=TIMEOUT)
        elapsed_ms = (time.perf_counter_ns() - start) / 1e6
        (out / f"{label}.out").write_bytes(result.stdout)
        (out / f"{label}.err").write_bytes(result.stderr)
        require(not result.returncode, f"{label}: exit {result.returncode}, see {out / (label + '.err')}")
        return result, elapsed_ms

    version = run([bender, "-v"], "version")[0].stdout.decode().strip()
    require(re.fullmatch(r"[^\r\n]+-[0-9a-f]{4,40}", version)
            and rev.startswith(version.rsplit("-", 1)[1]), "Bender build does not match checkout revision")
    compiler = run([cc, "--version"], "cc-version")[0].stdout.decode().strip()
    builds = {}
    for arm in ARMS:
        image = out / arm
        argv = [bender, "--aot", SOURCE.name, *AOT_FLAGS, "-o", str(image)]
        overrides = dict(build_settings(arm), CC=str(out / "record-cc"), BENDER_NATIVE_EXECUTORS="1",
                         PAIR_COUNT_CC_TRACE=str(out / f"{arm}.compiler-argv"))
        run(argv, f"build-{arm}", overrides)
        sites = check_markers(arm, out / f"{arm}-native")
        link = check_compile((out / f"{arm}.compiler-argv").read_bytes(), ROOT, image, cc)
        probe_image = out / f"{arm}-probe"
        probe_link = probe_command(link, probe_image)
        run(probe_link, f"build-{arm}-probe")
        if arm != "wpo":
            require(sha256(image.read_bytes()) != sha256(probe_image.read_bytes()),
                    f"{arm}: timed and probe images must differ")
        builds[arm] = dict(argv=argv, settings=overrides, link=link, probe_link=probe_link, sites=sites)

    def launch(workload, arm, phase, probe=False):
        label = f"{phase}-{workload}-{arm}"
        args = [workload, str(rounds)]
        if arm == "vm":
            argv = [bender, "--no-jit", SOURCE.name, *args]
            overrides = {"BENDER_NATIVE_EXECUTORS": "0"}
        else:
            argv = [f"./{arm}{'-probe' if probe else ''}", *args]
            overrides = {}
        result, elapsed_ms = run(argv, label, overrides)
        require(result.stdout == expected[workload], f"{label}: VM/oracle mismatch, see {out / (label + '.out')}")
        counts = check_stderr(result.stderr, label, arm, probe, rounds)
        return dict(workload=workload, arm=arm, argv=argv, elapsed_ms=elapsed_ms, artifact=label,
                    **({"counts": counts} if probe else {}))

    expected = {workload: oracle(workload, rounds) for workload in WORKLOADS}
    for workload, output in expected.items():
        (out / f"{workload}.expected").write_bytes(output)
    vm = [launch(workload, "vm", "check") for workload in WORKLOADS]
    probes = [launch(workload, arm, "probe", probe=True) for workload in WORKLOADS for arm in ARMS]
    warmups = [launch(workload, arm, "warmup") for workload in WORKLOADS for arm in reversed(ARMS)]
    blocks, loads = [], []
    for number, order in enumerate(block_orders(), 1):
        before = os.getloadavg()[0]
        blocks.append([launch(workload, arm, f"block-{number}") for workload, arm in order])
        loads.append([before, os.getloadavg()[0]])
    medians = {
        workload: {arm: statistics.median(sample["elapsed_ms"] for block in blocks for sample in block
                                         if sample["workload"] == workload and sample["arm"] == arm)
                   for arm in ARMS}
        for workload in WORKLOADS
    }
    require(revision() == rev and toolchain_hashes() == runtime
            and (out / SOURCE.name).read_bytes() == SOURCE.read_bytes(),
            "checkout, fixture, or Bender build changed during capture")
    files = {str(path.relative_to(out)): sha256(path.read_bytes())
             for path in sorted(out.rglob("*")) if path.is_file() and not path.is_relative_to(out / "cache")}
    report = dict(schema="wpo-writer-controls-v1", revision=rev, version=version, platform=platform.platform(),
                  rounds=rounds, settings=settings, compiler=compiler, toolchain=runtime, builds=builds,
                  vm=vm, probes=probes, warmups=warmups, blocks=blocks, loads=loads,
                  median_ms=medians, files=files)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return medians


def verify(directory, output):
    """Reconcile recorded launches without executing the captured binaries.

    AI-authored by OpenAI GPT-6.3 Astra.
    """
    report = json.loads((directory / "results.json").read_text())
    rounds = report["rounds"]
    rev = report["revision"]
    require(report["schema"] == "wpo-writer-controls-v1" and type(rounds) is int
            and 1 <= rounds <= 10_000_000 and re.fullmatch("[0-9a-f]{40}", rev)
            and re.fullmatch(r"[^\r\n]+-[0-9a-f]{4,40}", report["version"])
            and rev.startswith(report["version"].rsplit("-", 1)[-1])
            and (directory / "version.out").read_text().strip() == report["version"]
            and (directory / "cc-version.out").read_text().strip() == report["compiler"]
            and set(report["toolchain"]) == set(TOOLCHAIN)
            and all(re.fullmatch("[0-9a-f]{64}", h) for h in report["toolchain"].values())
            and set(report["builds"]) == set(ARMS), "invalid capture identity")
    hashes = {str(path.relative_to(directory)): sha256(path.read_bytes())
              for path in directory.rglob("*") if path.is_file() and path != directory / "results.json"
              and not path.is_relative_to(directory / "cache")}
    require(hashes == report["files"] and hashes[SOURCE.name] == sha256(SOURCE.read_bytes()),
            "changed artifacts or workload")
    settings = report["settings"]
    root = Path(settings["BENDER_TOOLS"]).parent
    out = Path(settings["XDG_CACHE_HOME"]).parent
    cc = settings["CC"]
    require(settings == dict(write.common_settings(root, out, cc), BENDER_TIMESLICE="0",
                             BENDER_QUANTUM_REFILL="0"), "unexpected common settings")
    cli = str(root / "build/bender")
    for arm in ARMS:
        build = report["builds"][arm]
        image = out / arm
        trace = f"{arm}.compiler-argv"
        link = check_compile((directory / trace).read_bytes(), root, image, cc)
        require(build == dict(argv=[cli, "--aot", SOURCE.name, *AOT_FLAGS, "-o", str(image)],
                              settings=dict(build_settings(arm), CC=str(out / "record-cc"),
                                            BENDER_NATIVE_EXECUTORS="1", PAIR_COUNT_CC_TRACE=str(out / trace)),
                              link=link, probe_link=probe_command(link, out / f"{arm}-probe"),
                              sites=check_markers(arm, directory / f"{arm}-native")),
                f"{arm}: inconsistent build")
        if arm != "wpo":
            require(hashes[arm] != hashes[f"{arm}-probe"], f"{arm}: identical probe")

    def check(sample, phase, workload, arm):
        probe = phase == "probe"
        label = f"{phase}-{workload}-{arm}"
        command = ([cli, "--no-jit", SOURCE.name] if arm == "vm"
                   else [f"./{arm}{'-probe' if probe else ''}"])
        elapsed = sample["elapsed_ms"]
        require(sample["artifact"] == label and sample["workload"] == workload and sample["arm"] == arm
                and sample["argv"] == [*command, workload, str(rounds)]
                and type(elapsed) in (int, float) and math.isfinite(elapsed) and elapsed > 0,
                f"{label}: invalid launch")
        require((directory / f"{label}.out").read_bytes() == oracle(workload, rounds),
                f"{label}: wrong output")
        counts = check_stderr((directory / f"{label}.err").read_bytes(), label, arm, probe, rounds)
        require(sample.get("counts") == (counts if probe else None), f"{label}: wrong counts")
        return counts

    for sample, workload in zip(report["vm"], WORKLOADS, strict=True):
        require((directory / f"{workload}.expected").read_bytes() == oracle(workload, rounds),
                f"{workload}: wrong reference")
        check(sample, "check", workload, "vm")
    probes = {}
    for phase, arms in (("probe", ARMS), ("warmup", ARMS[::-1])):
        for sample, pair in zip(report[phase + "s"], [(w, a) for w in WORKLOADS for a in arms], strict=True):
            counts = check(sample, phase, *pair)
            if phase == "probe":
                probes[pair] = counts
    rows = []
    for block, (samples, order, load) in enumerate(zip(report["blocks"], block_orders(),
                                                       report["loads"], strict=True), 1):
        require(len(load) == 2 and all(type(n) in (int, float) and math.isfinite(n) and n >= 0
                                       for n in load), "invalid load")
        for position, (sample, pair) in enumerate(zip(samples, order, strict=True), 1):
            check(sample, f"block-{block}", *pair)
            counts = probes[pair]
            rows.append([rev, block, position, *pair, rounds, sample["elapsed_ms"],
                         counts["i32"], counts["forward"], *load, hashes[pair[1]]])
    medians = {w: {a: statistics.median(row[6] for row in rows if row[3:5] == [w, a])
                   for a in ARMS} for w in WORKLOADS}
    require(medians == report["median_ms"], "incorrect medians")
    if output:
        with output.open("x", newline="") as stream:
            writer = csv.writer(stream, lineterminator="\n")
            writer.writerow(["revision", "block", "position", "workload", "arm", "rounds", "elapsed_ms",
                             "probe_i32", "probe_forward", "load_before_1m", "load_after_1m", "binary_sha256"])
            writer.writerows(rows)
    return medians


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", type=Path, help="fresh capture directory outside the checkout")
    mode.add_argument("--verify", type=Path, help="verify an existing controls directory offline")
    parser.add_argument("--csv", type=Path, help="write verified samples to a new file")
    parser.add_argument("--rounds", type=int, default=300_000, help="calls per workload and launch")
    args = parser.parse_args()
    if not 1 <= args.rounds <= 10_000_000:
        parser.error("--rounds must be within 1..10000000")
    try:
        directory = args.verify or (args.out.parent.resolve() / args.out.name)
        if args.out:
            measure(directory, args.rounds)
        print(json.dumps(verify(directory, args.csv), indent=2))
    except (OSError, KeyError, TypeError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
