"""AI-authored ordinary AOT affine-update differential and paired timing."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shlex
from statistics import median
import subprocess
from time import monotonic_ns

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
PERF = ROOT / "bench/micro/upstream/bender/perf.ben"
MARKER = "/* AI-authored bounded affine array update. */"

PLAN_NEGATIVES = """
(def plans (((require (os/getenv "AFFINE_PLANNER")) 'plans) :value))
(def d (disasm matmul!))
(def sites (plans d))
(assert (= 1 (length sites)))
(def h ((sites 0) :header))
(def words (array #@(d :bytecode-words)))
(def read-pc (+ h 4))
(put words read-pc (+ 128 (words read-pc)))
(assert (empty? (plans (merge d {:bytecode-words words}))))

# Change the backedge in both representations: a matching disassembly
# still cannot authorize a region whose latch targets a different PC.
(def bc (array #@(d :bytecode)))
(def latch (+ h 12))
(put bc latch '(jmp -11))
(put words read-pc ((d :bytecode-words) read-pc))
(put words latch (+ 256 (words latch)))
(assert (empty? (plans (merge d {:bytecode bc :bytecode-words words}))))
"""

DRIVER = """
(setdyn :affine-matmul matmul!)
(defn timed [name f check]
  (def start (os/clock :monotonic))
  (def result (f))
  (def elapsed (- (os/clock :monotonic) start))
  (check result)
  (print (string/format "%s %.0f" name (* 1e9 elapsed))))

(defn main [&]
  (if (os/getenv "AFFINE_TIME")
    (do
      (def n 20)
      (def left (array/new-filled (* n n) 0))
      (def right (array/new-filled (* n n) 0))
      (for i 0 (* n n)
        (put left i (* (- (mod i 17) 8) 0.25))
        (put right i (* (- (mod i 23) 11) 0.125)))
      (def out (array/new-filled (* n n) 0))
      (def expected (tuple #@(matmul! out left right n)))
      (for trial 0 5
        (timed "matmul" (fn [] (matmul! out left right n))
          (fn [x] (assert (deep= expected (tuple #@x)))))
        (timed "randmatstat" (fn [] (randmatstat-loops 1000))
          (fn [x] (assert (= 0.8104067694291972 x))))))
    (print (string/format "%.17g" (randmatstat-loops 1000)))))
"""


def replace_once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new, 1)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def run(out, blocks, sanitize):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "AFFINE_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_SCHED_RUNNEXT="0",
               BENDER_NO_PROFILE="1", BENDER_JIT="off", LC_ALL="C", TZ="UTC")
    vm = ROOT / "build/bender"

    def cmd(args, log, **settings):
        with (out / f"{log}.err").open("wb") as err:
            return subprocess.run(args, cwd=ROOT, env=env | settings, check=True,
                                  stdout=subprocess.PIPE, stderr=err, timeout=180).stdout

    perf = PERF.read_bytes()
    # Keep the explicit loop implementation and omit the separate linalg workloads.
    definitions, separator, _ = perf.partition(b"\n(defn randmatstat [t]\n")
    if not separator:
        raise ValueError(f"{PERF}: could not separate scalar definitions from the linalg workloads")
    source = out / "app.ben"
    source.write_bytes(definitions + DRIVER.encode())
    planner = out / "plan.ben"
    planner.write_bytes(definitions + PLAN_NEGATIVES.encode())
    cmd([vm, planner], "plan", AFFINE_PLANNER=str(ROOT / "tools/native-array-affine.ben"))
    runtime = ROOT / "build/libbender.a"
    cc = shlex.split(os.environ.get("CC", "cc"))
    flags = ["-std=c99", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
             "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core",
             "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NO_PGO",
             "-DBENDER_AOT_NATIVE_INIT", "-rdynamic"]
    if sanitize:
        flags += ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                  "-DBENDER_STATIC_ABI", "-DBENDER_NO_DYNAMIC_MODULES"]
        runtime = out / "runtime.o"
        cmd([*cc, *flags, "-c", ROOT / "build/c/bender.c", "-o", runtime], "sanitize-runtime")
        env.update(ASAN_OPTIONS="detect_leaks=0")

    def emit(arm, **settings):
        result = cmd([vm, "--aot", source, "--native", "--no-auto-pgo", "-c", "-o", out / arm],
                     f"{arm}-emit", **settings)
        (out / f"{arm}.emit").write_bytes(result)
        return out / f"{arm}-native/native.c"

    def link(name, image, native, proof=False):
        binary = out / name
        cmd([*cc, *flags, image, native, *([HERE / "proof.c"] if proof else []),
             runtime, "-lm", "-ldl", "-lpthread", "-o", binary], f"{name}-link")
        return binary

    on = emit("on", BENDER_NATIVE_ARRAY_AFFINE="1", BENDER_NATIVE_EXECUTORS="1")
    off = emit("off", BENDER_NATIVE_ARRAY_AFFINE="0", BENDER_NATIVE_EXECUTORS="1")
    native_text = on.read_text()
    assert native_text.count(MARKER) == 1 and MARKER not in off.read_text()
    image = out / "on.c"
    host = out / "proof-host.c"
    anchor = "      if (chunks_ok) {\n          /* mkimage appends"
    host.write_text(replace_once(image.read_text(), anchor, """
      if (chunks_ok) {
          extern int affine_proof(BenderTable *); status = affine_proof(chunk_env); chunks_ok = 0;
      }
""" + anchor))
    oracle = out / "oracle-native.c"
    anchor = "static Bender cfun_executor_register("
    guard_proof = ("\nint affine_check_guard(Bender x, int32_t n, int32_t *value) {\n"
                   "    return nx_affine_nonnegative_int(x, n, value);\n}\n")
    oracle.write_text(replace_once(native_text, anchor,
                      "#define bender_native_registry_add(x) ((void)0)\n"
                      "#define bender_native_register(f,x) 0\n" + anchor) + guard_proof)
    audit = out / "audit-native.c"
    observed = replace_once(native_text, "const int32_t a_crow", "affine_observe(0); const int32_t a_crow")
    observed = replace_once(observed, "if (a_stored == 2) NX_BOUNDARY(",
                           "affine_observe(1); if (a_stored == 2) affine_observe(2);\n"
                           "        if (a_stored == 2) NX_BOUNDARY(")
    poll_sites = re.findall(
        r"if \(bender_native_poll_visible\(&a_view, 1\)\) NX_EXIT\((\d+), BENDER_NATIVE_INTERRUPT\);",
        native_text)
    assert len(poll_sites) == 3
    for event, pc in enumerate(poll_sites, 3):
        match = f"if (bender_native_poll_visible(&a_view, 1)) NX_EXIT({pc}, BENDER_NATIVE_INTERRUPT);"
        observed = replace_once(observed, match, match.replace(" NX_EXIT", f" {{ affine_observe({event}); NX_EXIT") + " }")
    audit.write_text("extern void affine_observe(int);\n" + observed + guard_proof)
    flags.append(f"-DAFFINE_PROOF_READ={poll_sites[0]}")
    traces = {}
    for name, code, settings in (("vm", oracle, {}), ("audit", audit, {"AFFINE_AUDIT": "1"})):
        binary = link(name, host, code, proof=True)
        traces[name] = cmd([binary], name, **settings)
        (out / f"{name}.trace").write_bytes(traces[name])
    assert traces["vm"] == traces["audit"], "compare vm.trace and audit.trace"
    audit_line = next(line for line in (out / "audit.err").read_text().splitlines() if line.startswith("affine:"))
    report = {"authorship": "AI-authored C affine array update comparison",
              "vendored_sha256": digest(perf), "flags": flags, "platform": platform.platform(),
              "cases": traces["vm"].count(b"case "), "parks": traces["vm"].count(b"sig 12 "),
              "trace_sha256": digest(traces["vm"]), "observed": audit_line}

    # Full executor tier (same image and registrations), and the ordinary
    # defaults (specialization also admits the executor for this loop).
    full = {arm: link(f"full-{arm}", image, code) for arm, code in (("off", off), ("on", on))}
    ordinary = {}
    for arm in ("off", "on"):
        name = f"ordinary-{arm}"
        settings = {} if arm == "on" else {"BENDER_NATIVE_ARRAY_AFFINE": "0"}
        code = emit(name, **settings)
        assert code.read_text().count(MARKER) == (arm == "on")
        ordinary[arm] = link(f"app-{arm}", out / f"{name}.c", code)
    expected = cmd([vm, source], "source-check")
    assert float(expected) == 0.8104067694291972
    for app in (*full.values(), *ordinary.values()):
        assert cmd([app], f"{app.name}-check") == expected
    report["randmatstat_result"] = expected.decode().strip()
    if blocks:
        report["timing"] = {mode: timings(apps, blocks, cmd) for mode, apps in
                            (("full-tier", full), ("ordinary", ordinary))}
    (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({**report, "timing": {k: v["summary"] for k, v in report.get("timing", {}).items()}}, indent=2))


def timings(apps, blocks, cmd):
    rows = []
    for block in range(blocks):
        row = {}
        for arm in (("off", "on") if block % 2 == 0 else ("on", "off")):
            start = monotonic_ns()
            text = cmd([apps[arm]], f"{apps[arm].name}-timed", AFFINE_TIME="1")
            elapsed = monotonic_ns() - start
            samples = [(name, int(ns)) for name, ns in (ln.split() for ln in text.decode().splitlines())]
            row[arm] = {"process_ns": elapsed}
            for name in ("matmul", "randmatstat"):
                times = [ns for key, ns in samples if key == name]
                assert len(times) == 5
                row[arm][name] = times
        rows.append(row)
    summary = {}
    for name in ("matmul", "randmatstat"):
        off, on = ([median(row[arm][name][2:]) for row in rows] for arm in ("off", "on"))
        ratios = [b / a for a, b in zip(off, on)]
        summary[name] = {"off_ns": median(off), "on_ns": median(on),
                         "paired_ratio": median(ratios), "wins": sum(r < 1 for r in ratios)}
    return {"summary": summary, "blocks": rows}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--blocks", type=int, default=0)
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()
    if (platform.system(), platform.machine()) != ("Darwin", "arm64"):
        parser.error("the affine array experiment requires arm64 macOS")
    if args.blocks < 0 or args.sanitize and args.blocks:
        parser.error("timing requires a non-sanitized build and a nonnegative block count")
    run(args.output.resolve(), args.blocks, args.sanitize)
