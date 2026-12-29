"""AI-authored benchmark for the production loop-array layout.

From a native-executors build on a POSIX host with Python 3 and a C compiler:
    python3 -B bench/wpo_layout.py --out build/wpo-layout-run
Add --verify-only for the differential and telemetry checks without timing.
Add --indexed for the separately scored alternating-index recurrence.
Add --reuse-indices to include dominated index checks as a fourth arm.
Use --local-frame to compare the same reused checks with local vs VM slots.
Use --multi-header to compare these arms on a nested recurrence.
Use --finite-index to compare guarded local indices with proven indices.
WPO_MACHINE_BUILD can point at an alternate compatible runtime build directory.
"""

import argparse
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "bench/aot-loops"
KERNEL = "layout-pair"
AOT_ARMS = ("off", "on")
INDEXED_SOURCE = "layout-indexed.ben"
INDEXED_DRIVER = "layout-indexed-driver.ben"
FINITE_INDEX_SWITCH = "BENDER_WPO_LOOP_FINITE_INDEX"
FINITE_INDEX_EVIDENCE = {
    "off": dict(index_guards=0, reused_guards=0, local_frames=0, poll_views=0,
                proven_indices=0, unchecked_index_casts=0, index_branches=0),
    "local": dict(index_guards=2, reused_guards=9, local_frames=1, poll_views=0,
                  proven_indices=0, unchecked_index_casts=0, index_branches=2),
    "proven": dict(index_guards=0, reused_guards=9, local_frames=1, poll_views=0,
                   proven_indices=2, unchecked_index_casts=2, index_branches=0),
}
WORKLOADS = {
    "short": dict(n=8, calls=65536, probe_calls=256),
    "long": dict(n=512, calls=1024, probe_calls=4),
}
FORCED = dict(BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def kernel_body(source, ident):
    # The batch driver has its own polls, including several alternatives
    # for the same call. Only examine the selected kernel's descriptor.
    tag = b"nx_" + ident.encode("ascii")
    start = b"static BenderNativeStep " + tag + b"("
    end = b"static const BenderNativeCode " + tag + b"_code ="
    require(source.count(start) == source.count(end) == 1, (ident, "ambiguous kernel"))
    body, marker, _ = source.partition(start)[2].partition(end)
    require(marker and b"static BenderNativeStep nx_" not in body, (ident, "kernel boundary"))
    return body


def finite_index_evidence(source):
    # Proof comments do not establish that a cast was emitted.
    code = re.sub(rb"/\*.*?\*/|//[^\n]*", b" ", source, flags=re.S)
    return dict(
        proven_indices=source.count(b"/* WPO loop array proven index at PC "),
        index_branches=len(re.findall(rb"\bif\s*\(\s*\(unsigned\)\s*index\d+\s*>=", code)),
        unchecked_index_casts=len(re.findall(
            rb"(?m)^[ \t]*int index[0-9]+ = \(int\)bender_unwrap_number\(", code)),
    )


def aot_switches(arm, telemetry, multi_header=False):
    # The nested baseline already has single-header admission and index
    # reuse enabled. Only multi-header admission differs from "reuse".
    local = arm in ("local", "view", "proven")
    return {
        "BENDER_WPO_LOOP_ARRAY": str(int(multi_header or arm != "off")),
        "BENDER_WPO_LOOP_MULTI_HEADER": str(int(multi_header and arm != "off")),
        "BENDER_WPO_LOOP_INDEX_REUSE": str(int(multi_header or arm == "reuse" or local)),
        "BENDER_WPO_LOOP_LOCAL_FRAME": str(int(local)),
        "BENDER_WPO_LOOP_POLL_VIEW": str(int(arm == "view")),
        FINITE_INDEX_SWITCH: str(int(arm == "proven")),
        "BENDER_WPO_SITES": str(int(telemetry)),
    }


def nested_polls(body, ident, optimized):
    parts = body.split(b"if (bender_native_poll(1))")
    require(len(parts) == 3, (ident, "expected two backedges", len(parts) - 1))
    pcs = []
    for part in parts[1:]:
        if optimized:
            # The generated recovery is a straight-line block. Do not let
            # a later exit supply a missing saved PC or resume PC.
            block = re.match(rb"\s*\{([^{}]*)\}", part)
            require(block, (ident, "missing poll block"))
            recovery, ret, suffix = block[1].partition(b"return BENDER_NATIVE_INTERRUPT;")
            saved = re.findall(rb"bender_native_set_pc\(f, d->bytecode \+ (\d+)\);", recovery)
            resume = re.findall(rb"\*pc = d->bytecode \+ (\d+);", recovery)
            require(ret and not suffix.strip() and len(saved) == 1 and saved == resume,
                    (ident, "poll recovery", saved, resume))
            pcs.append(int(saved[0]))
        else:
            exit_site = re.match(rb"\s*NX_EXIT\((\d+),\s*BENDER_NATIVE_INTERRUPT\);", part)
            require(exit_site, (ident, "missing baseline poll exit"))
            pcs.append(int(exit_site[1]))
    require(pcs[0] != pcs[1], (ident, "duplicate backedge", pcs))
    return pcs


def parse(result, expected=None, *, timed=False):
    bits, ms = result.stdout.decode("ascii").strip().split(",")
    require(re.fullmatch(r"[0-9a-f]{16}", bits), (result.args, bits))
    require(expected is None or bits == expected, (result.args, bits, expected))
    ms = float(ms)
    require(math.isfinite(ms) and (ms > 0 if timed else ms == 0), (result.args, ms))
    return bits, ms


def profile(run, exe, path, args, expected, **settings):
    bits, _ = parse(run([exe, "--work-profile", path, *args],
                        BENDER_WPO_SITES="1", **settings), expected)
    return read_profile(path, bits)


def read_profile(path, bits):
    work = json.loads(path.read_text())
    sidecar = path.with_suffix(".json.sites.json")
    sites = json.loads(sidecar.read_text())
    require(work["schema"] == sites["schema"] == 1 and
            sites["dropped"] == sites["truncated"] == 0 and sites["sites"],
            (path, "incomplete work/site profile"))
    gc = work["advisory_gc"]
    for field, prior, key in (("count", "prior_allocations", "allocations"),
                              ("bytes", "prior_bytes", "requested_bytes")):
        require(sites[prior] + sum(row[field] for row in sites["allocations"]) == gc[key],
                (path, "allocation totals differ", key))
    rows = [row for row in work["top_native_ops"] if row["name"] == KERNEL]
    require(len(rows) <= 1, (path, "duplicate kernel rows", rows))
    return dict(bits=bits, profile=path.name, sites=sidecar.name, kernel=rows[0] if rows else None,
                native_ops=work["deterministic"]["native_ops"], allocations=gc["allocations"],
                requested_bytes=gc["requested_bytes"])


def measure(out, verify_only, indexed=False, reuse_indices=False, local_frame=False, poll_view=False,
            multi_header=False, finite_index=False):
    require(not (finite_index and (poll_view or multi_header)), "finite-index is a separate experiment")
    if poll_view or multi_header or finite_index:
        local_frame = True
    if local_frame:
        indexed = reuse_indices = True
    base, candidate = ("reuse", "local") if local_frame else ("on", "reuse")
    if poll_view:
        base, candidate = "local", "view"
    if finite_index:
        base, candidate = "local", "proven"
    aot_arms = ("off", base, candidate) if reuse_indices else AOT_ARMS
    arms = (*aot_arms, "c")
    runtime = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
    bender = runtime / "bender"
    cc = shutil.which(os.environ.get("CC", "cc"))
    require(bender.is_file() and (runtime / "libbender.a").is_file() and cc,
            "requires a native-executors runtime build and a C compiler")
    out.mkdir(parents=True, exist_ok=True)
    require(not any(out.iterdir()), f"--out must be empty: {out}")

    # --aot locates the runtime relative to BENDER_TOOLS.
    tree = out / "tree"
    tree.mkdir()
    for name, path in (("tools", ROOT / "tools"), ("src", ROOT / "src"), ("build", runtime)):
        (tree / name).symlink_to(path, target_is_directory=True)

    settings = dict(LC_ALL="C", CC=cc, BENDER_TOOLS=str(tree / "tools"), BENDER_JIT="off",
                    BENDER_NO_PROFILE="1", BENDER_NUM_THREADS="1", BENDER_TIMESLICE="0",
                    XDG_CACHE_HOME=str(out / "cache"))
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}

    def run(argv, *, expected_status=0, **options):
        result = subprocess.run(argv, cwd=out, stdin=subprocess.DEVNULL, capture_output=True,
                                env={**env, **settings, **options}, timeout=60)
        require(result.returncode == expected_status, (argv, result.returncode,
                                                       result.stdout, result.stderr))
        return result

    ben = SOURCE / "layout.ben"
    c = SOURCE / "layout.c"
    inputs = [ben, c, Path(__file__).resolve()]
    cflags = []
    if indexed:
        # Reuse the same driver, seed schedule, timing boundary and checksum.
        kernel = SOURCE / ("layout-nested.ben" if multi_header else INDEXED_SOURCE)
        _, marker, harness = ben.read_text().partition("(defn batch ")
        require(marker, "missing layout batch driver")
        ben = out / (kernel.stem + "-driver.ben")
        ben.write_text(kernel.read_text() + "\n" + marker + harness)
        inputs.extend([kernel, ben])
        cflags.append("-DLAYOUT_INDEXED")
        if multi_header:
            cflags.append("-DLAYOUT_NESTED")
    workloads = {name: dict(**workload, iterations=workload["n"] * workload["calls"])
                 for name, workload in WORKLOADS.items()}
    report = dict(schema=1, authorship="AI-authored", verify_only=verify_only,
                  revision=run(["git", "-C", ROOT, "rev-parse", "HEAD"]).stdout.decode().strip(),
                  platform=platform.platform(), machine=platform.machine(), cpus=os.cpu_count(),
                  runtime=str(runtime), bender_sha256=digest(bender),
                  runtime_sha256=digest(runtime / "libbender.a"),
                  cc_version=run([cc, "--version"]).stdout.decode().strip(),
                  source_sha256={path.name: digest(path) for path in inputs},
                  indices="alternating" if indexed else "fixed", reuse_indices=reuse_indices,
                  local_frame=local_frame, poll_view=poll_view, multi_header=multi_header,
                  environment=settings, workloads=workloads, warmup_calls=64,
                  load_before=os.getloadavg(), builds={}, checksums={}, probes={}, blocks=[])
    if finite_index:
        report["finite_index"] = True
        if not verify_only:
            short = run(["git", "-C", ROOT, "log", "-1", "--format=%h"]).stdout.decode().strip()
            require(runtime == (ROOT / "build").resolve()
                    and run([bender, "-v"]).stdout.decode().strip().endswith("-" + short)
                    and not run(["git", "-C", ROOT, "status", "--porcelain"]).stdout,
                    "timing requires a clean checkout and matching in-tree runtime")

    def build(label, argv, **options):
        result = run(argv, **options)
        log = out / f"{label}.build.log"
        log.write_bytes(result.stdout + result.stderr)
        exe = out / label
        receipt = dict(argv=list(map(str, argv)), environment=options, log=log.name,
                       bytes=exe.stat().st_size, sha256=digest(exe))
        report["builds"][label] = receipt
        return result.stdout.decode(), receipt

    def aot(arm, telemetry):
        label = f"probe-{arm}" if telemetry else arm
        exe = out / label
        argv = [bender, "build", ben, "--production", "--no-pgo", "--no-incremental", "--no-jit", "-o", exe]
        log, receipt = build(label, argv, **aot_switches(arm, telemetry, multi_header))
        selected = re.findall(rf"^native-executor (\d+) {KERNEL}(?: (\S+))?$", log, re.M)
        require(len(selected) == 1 and (selected[0][1] == "loop-array") == (arm != "off"),
                (label, "unexpected executor selection", selected))
        ident, kind = selected[0]
        generated = out / f"{label}-native" / "native.c"
        generated_source = generated.read_bytes()
        source = kernel_body(generated_source, ident)
        guards = len(re.findall(rb"int index\d+ = nx_loop_array_index\(", source))
        reused = source.count(b"WPO loop array reused index guard at PC ")
        frames = source.count(b"/* WPO loop array local frame */")
        views = source.count(b"bender_native_view_poll(&loop_view)")
        if multi_header:
            pcs = nested_polls(source, ident, arm != "off")
            receipt.update(backedge_pcs=pcs, loop_polls=len(pcs) if arm != "off" else 0)
            require(pcs == report["builds"]["probe-off"]["backedge_pcs"],
                    (label, "changed backedge PCs", pcs))
        evidence = dict(index_guards=guards, reused_guards=reused, local_frames=frames, poll_views=views)
        if finite_index:
            evidence.update(finite_index_evidence(source))
            require(evidence == FINITE_INDEX_EVIDENCE[arm], (label, "finite-index kernel evidence", evidence))
        else:
            require(views == int(arm == "view"), (label, "poll view selection", views))
            require(frames == int(arm in ("local", "view")), (label, "local frame selection", frames))
            if indexed:
                require(guards == {"off": 0, "on": 11, "reuse": 2, "local": 2, "view": 2}[arm],
                         (label, "variable access guards", guards))
                require(reused == (9 if arm in ("reuse", "local", "view") else 0),
                        (label, "reused index guards", reused))
        receipt.update(executor=dict(id=int(ident), kind=kind or None),
                       generated_sha256=digest(generated), **evidence)
        if not telemetry:
            require(receipt["executor"] == report["builds"][f"probe-{arm}"]["executor"],
                    (label, "executor selection differs from telemetry build"))
            require(b"bender_native_work_event(" not in generated_source,
                    (label, "generated site instrumentation"))
            refusal = run([exe, "--work-profile", out / f"{label}-unexpected.json", "0", "0"],
                          expected_status=2)
            require(b"--work-profile requires a telemetry-enabled native build" in refusal.stderr,
                    (label, refusal.stderr))
        return exe

    build("c", [cc, "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off", *cflags, c, "-o", out / "c"])
    probes = {arm: aot(arm, True) for arm in aot_arms}
    images = {arm: aot(arm, False) for arm in aot_arms}
    images["c"] = out / "c"
    vm = [bender, "--no-jit", ben]
    if multi_header:
        report["partial_groups"] = {}
        for length in ("0", "1", "3", "5", "6", "9"):
            expected, _ = parse(run([*vm, length, "7"]))
            row = report["partial_groups"][length] = {"vm": expected}
            for arm, image in images.items():
                row[arm], _ = parse(run([image, length, "7"]), expected)
    for name, workload in workloads.items():
        n, calls, probe_calls = (str(workload[key]) for key in ("n", "calls", "probe_calls"))
        oracle, _ = parse(run([*vm, n, calls]))
        checksums = {"vm": oracle}
        for arm, image in images.items():
            checksums[arm], _ = parse(run([image, n, calls]), oracle)
            if arm != "c":
                checksums[f"{arm}-forced"], _ = parse(run([image, n, calls], **FORCED), oracle)
        report["checksums"][name] = checksums

        probe_bits, _ = parse(run([*vm, n, probe_calls]))
        c_bits, _ = parse(run([images["c"], n, probe_calls]), probe_bits)
        observed = {arm: profile(run, exe, out / f"probe-{name}-{arm}.json",
                                 [n, probe_calls], probe_bits)
                    for arm, exe in probes.items()}
        forced = profile(run, probes[base], out / f"probe-{name}-forced.json", [n, probe_calls],
                         probe_bits, **FORCED)
        for arm, evidence in observed.items():
            kernel = evidence["kernel"]
            require(kernel and kernel["id"] == report["builds"][f"probe-{arm}"]["executor"]["id"] and
                    kernel["entries"] == workload["probe_calls"] and
                    kernel["ops"] > workload["n"] * workload["probe_calls"],
                    (name, arm, "missing linked kernel work", kernel))
        on, off = observed[base], observed["off"]
        if reuse_indices:
            combined = observed[candidate]
            require(combined["kernel"] == on["kernel"] and combined["allocations"] == on["allocations"],
                    (name, candidate, "changed retired work or allocations", on, combined))
            fallback = profile(run, probes[candidate], out / f"probe-{name}-{candidate}-forced.json",
                               [n, probe_calls], probe_bits, **FORCED)
            require(fallback["kernel"] is None and fallback["allocations"] == off["allocations"],
                    (name, "unexpected work on forced fallback", fallback))
            observed[candidate + "_forced"] = fallback
        require(on["kernel"]["vm_exits"] == 0 and forced["kernel"] is None,
                (name, "unexpected loop-array fallback or forced execution", on, forced))
        saved = off["allocations"] - on["allocations"]
        if indexed:
            require(saved == 2 * workload["probe_calls"] and forced["allocations"] == off["allocations"],
                    (name, "expected both arrays to be eliminated on each call", on, off, forced))
        require(saved > 0 and on["allocations"] < forced["allocations"],
                (name, "loop-array did not reduce allocations", on, off, forced))
        report["probes"][name] = dict(vm_bits=probe_bits, c_bits=c_bits, **observed, forced=forced,
                                      allocations_saved=saved)

    if not verify_only:
        # Each order runs twice, once with each workload order. Each arm
        # occupies each position equally often over the 12 or 48 blocks.
        for workload_order in (list(workloads), list(reversed(workloads))):
            for order in itertools.permutations(arms):
                block = dict(order=order, workload_order=workload_order, samples={},
                             load_before=os.getloadavg())
                for name in workload_order:
                    workload = workloads[name]
                    args = [str(workload["n"]), str(workload["calls"]), "time"]
                    block["samples"][name] = {}
                    for arm in order:
                        bits, ms = parse(run([images[arm], *args]), report["checksums"][name]["vm"],
                                         timed=True)
                        block["samples"][name][arm] = dict(bits=bits, ms=ms)
                block["load_after"] = os.getloadavg()
                report["blocks"].append(block)
    report["median_ms"] = {
        name: {arm: statistics.median(block["samples"][name][arm]["ms"] for block in report["blocks"])
               for arm in arms}
        for name in workloads
    } if report["blocks"] else {}
    report["load_after"] = os.getloadavg()
    results = out / "results.json"
    results.write_text(json.dumps(report, indent=2) + "\n")
    print(f"Loop-array verification passed: {results}")
    if not verify_only:
        print(json.dumps(report["median_ms"], indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="empty directory for results and build artifacts")
    parser.add_argument("--verify-only", action="store_true", help="verify without timing blocks")
    parser.add_argument("--indexed", action="store_true", help="alternate both live element indices")
    parser.add_argument("--reuse-indices", action="store_true", help="include the guarded index reuse arm")
    parser.add_argument("--local-frame", action="store_true", help="compare reused indices with local slots")
    experiments = parser.add_mutually_exclusive_group()
    experiments.add_argument("--poll-view", action="store_true", help="compare local slots with inline scheduler polls")
    experiments.add_argument("--multi-header", action="store_true", help="compare nested loops with two backedges")
    experiments.add_argument("--finite-index", action="store_true", help="compare guarded and proven local indices")
    args = parser.parse_args()
    measure(args.out.resolve(), args.verify_only, args.indexed or args.reuse_indices, args.reuse_indices,
            args.local_frame, args.poll_view, args.multi_header, args.finite_index)


if __name__ == "__main__":
    main()
