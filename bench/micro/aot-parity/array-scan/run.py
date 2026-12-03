"""AI-authored build, correctness gates and paired timing for the AOT scan pilot."""

import argparse
import hashlib
import itertools
import json
import os
import platform
import shlex
import subprocess
import sys
import time
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "quicksort")]
from compile import compile_native, compile_runtime, explain, once, regions
from measure import LINK_FLAGS, PARITY, SETTINGS, counter_free, sha, sources


def run(out, runtime, sanitize=False):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("SCAN_", "SORT_", "BENDER_", "JANET_"))}
    env.update(SETTINGS, BENDER_TOOLS=str(runtime / "tools"))
    cc = shlex.split(os.environ.get("CC", "cc"))
    vm = runtime / "build/bender"
    costs = {}

    def cmd(args, log, **opts):
        t = time.perf_counter_ns()
        p = subprocess.run(
            args, cwd=runtime, capture_output=True, env={**env, **opts}, timeout=240, check=False
        )
        elapsed = (time.perf_counter_ns() - t) / 1e6
        (out / (log + ".err")).write_bytes(p.stderr)
        (out / (log + ".out")).write_bytes(p.stdout)
        if p.returncode:
            raise RuntimeError(f"{log}: {p.returncode}\n" + p.stderr[-3000:].decode(errors="replace"))
        return p.stdout, elapsed

    src = out / "app.ben"
    src.write_text(sources() + (HERE / "fixture.ben").read_text())
    _, costs["analysis"] = cmd(
        [vm, HERE / "sites.ben", runtime / "tools/callgraph.ben", src, out / "sites"], "plan"
    )
    sites = regions(out / "sites")
    (out / "explain.json").write_text(json.dumps(explain(sites), indent=2) + "\n")
    assert {s["function"] for s in sites} >= {"qsort!", "feature-prefix"}
    _, costs["emit"] = cmd([vm, "--aot", src, "--native", "--no-auto-pgo", "-c", "-o", out / "app"], "emit")
    native = (out / "app-native/native.c").read_text()
    image = out / "app.c"
    common = [
        "-std=c99",
        "-g",
        "-Ibuild",
        "-Isrc/include",
        "-iquote",
        "src/core",
        "-Isrc/conf",
        "-DBENDER_NATIVE_EXECUTORS",
        "-DBENDER_NATIVE_TELEMETRY=0",
    ]
    original = counter_free((runtime / "build/c/bender.c").read_text())
    candidate = compile_runtime(original, sites)
    kinds = {"stock": original, "shared": candidate, "audit": candidate}
    for kind, text in kinds.items():
        c = out / (kind + ".c")
        c.write_text(text)
        flags = [] if kind != "audit" else ["-DASCAN_AUDIT", f"-DASCAN_SITES={len(sites)}"]
        _, costs[kind] = cmd(
            [*cc, *common, *flags, "-O2", "-fPIC", "-fvisibility=hidden", "-c", c, "-o", out / (kind + ".o")],
            kind + "-build",
        )
    host = out / "host.c"
    anchor = "      if (chunks_ok) {\n          /* mkimage appends"
    host.write_text(
        once(
            image.read_text(),
            anchor,
            """      if (chunks_ok && getenv("SCAN_PROOF")) {
          extern int scan_proof(BenderTable *); status = scan_proof(chunk_env); chunks_ok = 0;
      }
"""
            + anchor,
        )
    )
    arms = ("stock", "off", "on")
    for arm, kind, observed in [(a, "stock" if a == "stock" else "shared", False) for a in arms] + [
        ("audit-on", "audit", True),
        ("audit-off", "audit", True),
    ]:
        text = native if kind == "stock" else compile_native(native, sites, arm.endswith("on"))
        if observed:
            anchor = "void native_init(BenderTable *env) {"
            text = once(text, anchor, anchor + "\n    extern void ascan_report(void); atexit(ascan_report);")
        c = out / (arm + "-native.c")
        c.write_text(text)
        _, costs["link-" + arm] = cmd(
            [
                *cc,
                *common,
                *LINK_FLAGS,
                host if observed else image,
                c,
                *([HERE / "proof.c"] if observed else []),
                out / (kind + ".o"),
                "-lm",
                "-ldl",
                "-lpthread",
                "-o",
                out / arm,
            ],
            "link-" + arm,
        )
    # Freeze all gates before opening any timing blocks.
    golden = json.loads((PARITY / "vector-check.json").read_text())["sha256"]
    checks = {}
    for arm in (*arms, "audit-on", "audit-off"):
        folder = out / (arm + "-vectors")
        folder.mkdir()
        cmd([out / arm], arm + "-check", SORT_CHECK=str(folder), SCAN_PHASE="check")
        checks[arm] = {p.name: sha(p) for p in folder.iterdir()}
        assert checks[arm] == {k: v for k, v in golden.items() if k.startswith(("uniform.", "duplicates."))}

    def proof(arm, **kw):
        return cmd(
            [out / arm],
            arm + "-proof" + kw.get("BENDER_NATIVE_EXECUTORS", ""),
            SCAN_PHASE="proof",
            SCAN_PROOF="1",
            BENDER_SCHED_RUNNEXT="0",
            **kw,
        )[0]

    oracle = out / "vm-noreg.c"
    anchor = "static Bender cfun_executor_register(int32_t argc, Bender *argv)"
    oracle.write_text(
        once(
            native,
            anchor,
            "#define bender_native_registry_add(n) ((void)0)\n"
            "#define bender_native_register(f,n) 0\n" + anchor,
        )
    )
    cmd(
        [
            *cc,
            *common,
            *LINK_FLAGS,
            host,
            oracle,
            HERE / "proof.c",
            out / "stock.o",
            "-lm",
            "-ldl",
            "-lpthread",
            "-o",
            out / "vm-oracle",
        ],
        "link-oracle",
    )
    traces = [proof("vm-oracle", SCAN_VM_ORACLE="1"), proof("audit-off"), proof("audit-on")]
    assert traces[0] == traces[1] == traces[2], "park, frame, value or error mismatch (see *proof*.out)"
    if sanitize:
        san = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fwrapv"]
        cmd(
            [
                *cc,
                *common,
                *san,
                "-DASCAN_AUDIT",
                f"-DASCAN_SITES={len(sites)}",
                "-O2",
                "-fPIC",
                "-fvisibility=hidden",
                "-c",
                out / "audit.c",
                "-o",
                out / "sanitize.o",
            ],
            "sanitize-build",
        )
        cmd(
            [
                *cc,
                *common,
                *LINK_FLAGS,
                *san,
                host,
                out / "audit-on-native.c",
                HERE / "proof.c",
                out / "sanitize.o",
                "-lm",
                "-ldl",
                "-lpthread",
                "-o",
                out / "sanitize",
            ],
            "sanitize-link",
        )
        assert proof("sanitize") == traces[0]

    def counts(arm):
        rows = [
            l.split()
            for l in (out / (arm + "-proof.err")).read_text().splitlines()
            if l.startswith("scan-site ")
        ]
        return [list(map(int, l[2:])) for l in rows]

    hits = counts("audit-on")
    assert all(not any(r) for r in counts("audit-off")) and len(hits) == len(sites)
    assert all(r[0] and r[1] for r in hits) and all(sum(r[i] for r in hits) for i in range(2, 6))

    startup = {a: [] for a in arms}
    blocks = []
    for i, order in enumerate(itertools.permutations(arms)):
        block = {}
        for arm in order:
            startup[arm].append(cmd([out / arm], f"startup-{i}-{arm}", SCAN_PHASE="startup")[1])
        for phase in ("full-sort", "threshold"):
            samples = {}
            for arm in order:
                text, ms = cmd([out / arm], f"{i}-{phase}-{arm}", SCAN_PHASE=phase)
                rows = [line.split(",") for line in text.decode().splitlines()]
                assert len(rows) == 12 and all(
                    float(v) == (0.48583715455486565 if phase == "full-sort" else 4999) for ns, v in rows
                )
                samples[arm] = {"warm_ns": [int(ns) for ns, v in rows[2:]], "process_ms": ms}
            block[phase] = samples
        blocks.append({"order": order, "phases": block})
    summary = {}
    for phase in blocks[0]["phases"]:
        m = {a: [median(b["phases"][phase][a]["warm_ns"]) / 1e6 for b in blocks] for a in arms}
        summary[phase] = {
            "median_ms": {a: median(x) for a, x in m.items()},
            "paired": {
                a: {
                    "ratio": median(x / y for x, y in zip(m["on"], m[a])),
                    "wins": sum(x < y for x, y in zip(m["on"], m[a])),
                }
                for a in ("off", "stock")
            },
        }
    receipt = {
        "authorship": "AI-authored experimental AOT scan lowering; unscored",
        "host": platform.platform(),
        "runtime": cmd(["git", "rev-parse", "HEAD"], "revision")[0].decode().strip(),
        "sizes": {a: (out / a).stat().st_size for a in arms},
        "hashes": {
            a: sha(out / a)
            for a in (*arms, "vm-oracle", "audit-on", "audit-off", "shared.o", "app.c", "app.ben")
        },
        "plan": explain(sites),
        "checks": checks["on"],
        "cases": traces[2].count(b"case "),
        "parks": sum(l.startswith(b"signal ") and b" frame " in l for l in traces[2].splitlines()),
        "trace_sha256": hashlib.sha256(traces[2]).hexdigest(),
        "startup_load_exit_ms": startup,
        "queued_peer": traces[2].splitlines()[-1].decode(),
        "asan_ubsan_same_trace": sanitize,
        "site_counts": hits,
        "counters": ["reads", "jumps", "bounds", "slow_cmp", "park_read", "park_jump"],
        "offline_ms": costs,
        "summary": summary,
        "blocks": blocks,
    }
    (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("--runtime", type=Path, default=PARITY.parents[2])
    p.add_argument("--sanitize", action="store_true", help="also compare an ASan/UBSan audit build to the VM")
    a = p.parse_args()
    run(a.out.resolve(), a.runtime.resolve(), a.sanitize)
