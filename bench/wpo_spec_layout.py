"""AI-authored comparison of ordinary and typed layouts in two Game ports.

Run with Python 3, a prebuilt Bender checkout, and a C compiler:
    python3 -B bench/wpo_spec_layout.py --out build/wpo-spec-layout
WPO_MACHINE_BUILD selects another checkout's build/ directory; CC selects
the C compiler. Use --verify-only to check both sizes without collecting times.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
import time

from bench_all import PASSES, ROOT


GAME = ROOT / "bench/benchmarksgame"
SIZES = {"fannkuch": (7, 10), "nbody": (1000, 5000000)}
BENDER_ARMS = ("ordinary", "typed-hinted", "typed-inferred", "spec-off", "spec-on")
ARMS = (*BENDER_ARMS, "c")
AOT_FLAGS = ("--native", "--no-auto-pgo", "--no-jit")
C_FLAGS = ("-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off")
WPO = {f"BENDER_WPO_{name}": "1" for name in PASSES}
FORCED = {"BENDER_NATIVE_FORCE_DEOPT": "1", "BENDER_NATIVE_NO_CONTINUATION": "1"}
TIMEOUT = 240
REGISTRATION = rb"native_init: registered ([1-9][0-9]*) wrappers\n"

# Match complete allocation lines and signatures. The unhinted arm removes
# the same signature metadata whose array kinds the hinted arm updates.
ALLOCATIONS = {
    "fannkuch": (
        ("  (def perm1 (array/new-filled n 0))", "  (def perm1 (int-array n 0))"),
        ("  (def count (array/new-filled n 0))", "  (def count (int-array n 0))"),
        ("  (def q (array/new-filled n 0))", "  (def q (int-array n 0))"),
        ("  (def out (array/new-filled 1 0))", "  (def out (int-array 1 0))"),
    ),
    "nbody": (("  (def a (array/new-filled NB 0.0))", "  (def a (double-array NB 0.0))"),),
}
SIGNATURES = {
    "fannkuch": (
        ("(defn count-flips", " {:hint {:params [:array :array] :returns :long}}", " [q perm]"),
        ("(defn fannkuch-core", "\n  {:hint {:params [:array :array :array :long :array] :returns :double}}",
         "\n  [perm1 count q n out]"),
    ),
    "nbody": (
        ("(defn offset-momentum", " {:hint {:params [:array :array :array :array] :returns :array}}",
         "\n  [vxs vys vzs ms]"),
        ("(defn advance", "\n  {:hint {:params [:double :array :array :array :array :array :array :array]\n"
         "          :returns :array}}", "\n  [dt xs ys zs vxs vys vzs ms]"),
        ("(defn energy", "\n  {:hint {:params [:array :array :array :array :array :array :array]\n"
         "          :returns :double}}", "\n  [xs ys zs vxs vys vzs ms]"),
    ),
}
# The typed-array analysis accepts :s32-array even on runtimes whose Tier-A
# callgraph diagnostics reject that spelling as an ABI hint.
HINT_KIND = {"fannkuch": ":s32-array", "nbody": ":f64-array"}


def replace_line_anchor(source, old, new, name):
    updated, count = re.subn(f"^{re.escape(old)}$", lambda _: new, source, flags=re.MULTILINE)
    if count != 1:
        raise ValueError(f"{name}: expected exactly one source anchor {old!r}")
    return updated


def typed_source(name, source, *, hinted):
    if source.count("array/new-filled") != len(ALLOCATIONS[name]):
        raise ValueError(f"{name}: unexpected array/new-filled count")
    if source.count(":hint") != len(SIGNATURES[name]):
        raise ValueError(f"{name}: unexpected :hint count")
    for old, new in ALLOCATIONS[name]:
        source = replace_line_anchor(source, old, new, name)
    for start, metadata, parameters in SIGNATURES[name]:
        typed = metadata.replace(":array", HINT_KIND[name]) if hinted else ""
        source = replace_line_anchor(source, start + metadata + parameters,
                                     start + typed + parameters, name)
    return source


def spec_source(name, source):
    """Both Spec arms share this exact file; only their compiler flag differs."""
    source = typed_source(name, source, hinted=False)
    declarations = []
    for signature, metadata, _ in SIGNATURES[name]:
        function = signature.split()[1]
        vector = f"(s/tvec {HINT_KIND[name].removesuffix('-array')})"
        args = re.search(r":params \[([^]]+)\]", metadata)[1].split()
        types = {":long": "int?", ":double": "number?", ":array": vector}
        fields = " ".join(types[kind] for kind in args)
        ret = types[re.search(r":returns (:\w+)", metadata)[1]]
        declarations.append(f"(s/fdef {function} :args (s/tuple {fields}) :ret {ret})")
    source = replace_line_anchor(source, "(defn main [&]", "\n".join(declarations) + "\n\n(defn main [&]", name)
    return "(import bender.clj.spec :as s)\n" + source


def block_orders():
    """Balance positions and ordered neighbors by pairing rotations with their reversals."""
    n = len(ARMS)
    # Start in the middle of the cyclic order, then take alternating sides.
    positions = [(i + 1) // 2 if i % 2 else -(i // 2) for i in range(n)]
    for offset in range(n):
        order = tuple(ARMS[(offset + position) % n] for position in positions)
        yield tuple(SIZES), order
        yield tuple(reversed(SIZES)), order[::-1]


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def fingerprint(path):
    return {"path": str(path), "sha256": sha256(path.read_bytes())}


def checked_output(result, expected, *, native=False):
    registration = re.fullmatch(REGISTRATION, result.stderr) if native else None
    if result.returncode or result.stdout != expected or (result.stderr and registration is None):
        raise RuntimeError(
            f"{result.args}: exit {result.returncode}, expected {expected!r}, "
            f"got stdout {result.stdout!r}, stderr {result.stderr!r}"
        )
    return {"stdout_sha256": sha256(result.stdout),
            "reported_wrappers": int(registration[1]) if registration else None}


def require_success(result, log=None):
    if result.returncode:
        details = f"see {log}" if log else repr(result.stderr)
        raise RuntimeError(f"{result.args}: exit {result.returncode}; {details}")
    return result.stdout.decode("utf-8").strip()


def measure(out, verify_only):
    build = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
    runtime = build.parent
    bender, archive, header = (build / name for name in ("bender", "libbender.a", "bender.h"))
    tools = runtime / "tools"
    cc = shutil.which(os.environ.get("CC", "cc"))
    if (build.name != "build" or not (tools / "callgraph.ben").is_file()
            or not all(path.is_file() for path in (bender, archive, header)) or not cc):
        raise ValueError("requires a prebuilt Bender checkout (WPO_MACHINE_BUILD=.../build) and CC")
    cc = str(Path(cc).absolute())
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        raise ValueError(f"--out must be empty: {out}")

    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    settings = dict(LC_ALL="C", CC=cc, BENDER_TOOLS=str(tools), BENDER_PATH=str(runtime / "lib"),
                    BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_LANES="0",
                    BENDER_NUM_THREADS="1", XDG_CACHE_HOME=str(out / "cache"))
    env.update(settings)

    def run(argv, settings=None):
        return subprocess.run(argv, cwd=out, env={**env, **(settings or {})},
                              stdin=subprocess.DEVNULL, capture_output=True, timeout=TIMEOUT)

    def compile_arm(argv, exe, settings=None):
        result = run(argv, settings)
        log = exe.with_suffix(".build.log")
        log.write_bytes(result.stdout + result.stderr)
        output = require_success(result, log)
        receipt = dict(argv=list(map(str, argv)), log=str(log.relative_to(out)), **fingerprint(exe))
        if settings:
            receipt["hint_diagnostics"] = re.findall(r"^hint-bad .*", output, re.MULTILINE)
            receipt["compiler_flags"] = settings
            receipt["spec_candidates"] = re.findall(r"wpo-spec candidate .*", result.stderr.decode())
        return receipt

    report = dict(
        schema=1, authorship="AI-authored", verify_only=verify_only,
        revision=require_success(run(["git", "-C", ROOT, "rev-parse", "HEAD"])),
        platform=platform.platform(), machine=platform.machine(), cpus=os.cpu_count(),
        python_version=platform.python_version(), runner=fingerprint(Path(__file__).resolve()),
        bender=dict(version=require_success(run([bender, "--version"])),
                    checkout_revision=require_success(run(["git", "-C", runtime, "rev-parse", "HEAD"])),
                    **fingerprint(bender), archive=fingerprint(archive), header=fingerprint(header)),
        cc_version=require_success(run([cc, "--version"])),
        environment=settings, wpo_compile_environment=WPO, forced_deopt_environment=FORCED,
        timeout_seconds=TIMEOUT, timer="process wall clock via perf_counter_ns, including startup and I/O",
        workloads={}, blocks=[], median_ms={},
    )
    images, expected_perf = {}, {}
    for name, (check_n, perf_n) in SIZES.items():
        case = out / name
        case.mkdir()
        canonical = GAME / f"{name}.ben"
        c_source = GAME / "ports/c" / f"{name}.c"
        source = canonical.read_bytes().decode("utf-8")
        sources = {"ordinary": canonical, "c": c_source}
        for arm in BENDER_ARMS[1:]:
            if arm.startswith("spec-"):
                generated = case / "spec.ben"
                generated.write_text(spec_source(name, source), encoding="utf-8")
                sources[arm] = generated
                continue
            generated = case / f"{arm}.ben"
            generated.write_bytes(typed_source(name, source, hinted=arm == "typed-hinted").encode("utf-8"))
            sources[arm] = generated

        expected_paths = (GAME / "expected" / f"{name}.{check_n}.out",
                          GAME / "expected/perf" / f"{name}.{perf_n}.out")
        checks = {}
        builds = {}
        report["workloads"][name] = dict(check_n=check_n, perf_n=perf_n, checks=checks, builds=builds,
                                         sources={arm: fingerprint(path) for arm, path in sources.items()},
                                         expected={str(n): fingerprint(p) for n, p in
                                                   zip((check_n, perf_n), expected_paths)})
        expected_check, expected_perf[name] = (path.read_bytes() for path in expected_paths)
        checks["check_vm"] = {}
        for arm in BENDER_ARMS:
            vm_command = [bender, "--no-jit", "-w", "0", sources[arm], str(check_n)]
            checks["check_vm"][arm] = dict(argv=list(map(str, vm_command)),
                                           **checked_output(run(vm_command), expected_check))
        images[name] = {}
        for arm in ARMS:
            exe = case / arm
            images[name][arm] = exe
            if arm == "c":
                info = compile_arm([cc, *C_FLAGS, c_source, "-o", exe, "-lm"], exe)
            else:
                flags = dict(WPO, BENDER_WPO_SPEC="1" if arm == "spec-on" else "0")
                if arm.startswith("spec-"):
                    flags["BENDER_WPO_NOTES"] = "1"
                info = compile_arm([bender, "--aot", sources[arm], *AOT_FLAGS, "-o", exe], exe, flags)
                if bool(info["spec_candidates"]) != (arm == "spec-on"):
                    raise RuntimeError(f"{name}/{arm}: incorrect Spec candidate selection; see {info['log']}")
                native = exe.with_name(f"{arm}-native")
                for filename in ("native.c", "native-executors.txt"):
                    artifact = native / filename
                    if artifact.is_file():
                        info[filename] = fingerprint(artifact)
            builds[arm] = info

            command = [exe, str(check_n)]
            is_native = arm in BENDER_ARMS
            checks[arm] = {"check": checked_output(run(command), expected_check, native=is_native)}
            if is_native:
                checks[arm]["check_forced"] = checked_output(run(command, FORCED),
                                                             expected_check, native=True)
            checks[arm]["performance"] = checked_output(run([exe, str(perf_n)]),
                                                        expected_perf[name], native=is_native)
        print(f"{name}: exact outputs verified at N={check_n} and N={perf_n}", flush=True)

    if not verify_only:
        for workload_order, order in block_orders():
            row = dict(workload_order=workload_order, order=order, samples_ms={},
                       load_before=os.getloadavg())
            for name in workload_order:
                samples = {}
                for arm in order:
                    start = time.perf_counter_ns()
                    result = run([images[name][arm], str(SIZES[name][1])])
                    elapsed_ms = (time.perf_counter_ns() - start) / 1_000_000
                    checked_output(result, expected_perf[name], native=arm in BENDER_ARMS)
                    samples[arm] = elapsed_ms
                row["samples_ms"][name] = samples
            row["load_after"] = os.getloadavg()
            report["blocks"].append(row)
        report["median_ms"] = {
            name: {arm: statistics.median(block["samples_ms"][name][arm] for block in report["blocks"])
                   for arm in ARMS}
            for name in SIZES
        }

    results = out / "results.json"
    results.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Layout comparison: {results}")
    if not verify_only:
        print(json.dumps(report["median_ms"], indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path, help="empty directory for results and artifacts")
    parser.add_argument("--verify-only", action="store_true", help="validate outputs without measurement")
    args = parser.parse_args()
    try:
        measure(args.out.resolve(), args.verify_only)
    except (ValueError, OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        parser.exit(1, f"{parser.prog}: {exc}\n")


if __name__ == "__main__":
    main()
