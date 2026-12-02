"""AI-authored exact-shape AOT Mandelbrot proof and isolated warm panel."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import runpy
import statistics
import subprocess
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
VM = ROOT / "build/bender"
LIB = ROOT / "build/libbender.a"
SUITE = HERE.parent / "upstream"
WORDS = (539, 66331, 1067, 1342440740, 1180958, 33687050, 50530058, 117835782,
         67634722, 132638, 3100, 33687050, 50530058, 117835784, 525830, 133163,
         34080522, 50792202, 17236742, 393755, 17040389, 4294962716, 1027)
# From the parent witness's native.c, replacing only nx_2 with nx_shape.
EXACT_EXECUTOR = "56fa239a0a5c378da81683667241bab517e310c31bab0ba7e1ee63d673a795d2"
PRELUDE = "0b2b148de63d17ad51d0e5b96b27990ac44211e0e5795d7abf3d80ee0fd8608f"
SETTINGS = dict(BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1",
                BENDER_NATIVE_EXECUTORS="1", BENDER_NATIVE_SCALAR_STRIPS="1",
                BENDER_TOOLS=str(ROOT / "tools"))
ENV = {k: v for k, v in os.environ.items()
       if not k.startswith(("BENDER_", "JANET_", "JULIA_", "AOT_MANDEL_", "AOT_VECTOR_"))}
ENV.update(SETTINGS)
INCLUDES = ["-I", ROOT / "build", "-I", ROOT / "src/include"]
FLAGS = ["-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off"]
OPT_IN = ["-DMANDEL_WITNESS_OPT_IN", "-DBENDER_NO_PGO", "-DBENDER_NATIVE_TELEMETRY=0"]


def sha(obj):
    raw = obj.read_bytes() if isinstance(obj, Path) else obj.encode()
    return hashlib.sha256(raw).hexdigest()


def run(cmd, **settings):
    return subprocess.run(cmd, cwd=ROOT, env=dict(ENV, **settings), check=True,
                          timeout=120, text=True, capture_output=True)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def rewrite(native):
    # Match the encoded words uniquely, then check the entire generic executor:
    # entry switch, labels/ops/operands, macros and the descriptor after it.
    words = ",".join(map(str, WORDS))
    hits = re.findall(rf"^static const uint32_t (nx_\d+)_words\[\] = \{{{words}\}};$",
                      native, re.M)
    require(len(hits) == 1, f"expected one exact Mandelbrot instruction array, got {hits}")
    tag, = hits
    marker = "static int nx_s4_pure_cfun("
    prelude = native.split(marker, 1)[0]
    require(sha(prelude) == PRELUDE, "unexpected native C prelude; review boxing/FP lowering")
    start = native.index(f"static BENDER_THREAD_LOCAL uint64_t {tag}_entries,")
    stop = native.index(";\n", native.index(f"static const BenderNativeCode {tag}_code = ", start)) + 2
    generic = native[start:stop]
    tag_pattern = rf"\b{tag}(?=\b|_)"
    require(sha(re.sub(tag_pattern, "nx_shape", generic)) == EXACT_EXECUTOR,
            "exact executor/descriptor shape changed; review before changing the witness")
    require(native.count(f"bender_native_registry_add(&{tag}_code);") == 1,
            "witness descriptor not registered exactly once")
    insertion = "L0:;\n"
    require(generic.count(insertion) == 1, "ambiguous PC0 entry")
    body = (HERE / "mandel-register.inc").read_text()
    candidate = generic.replace(insertion, insertion + body)
    prefix = "#include <float.h>\n"
    full = prefix + native[:start] + candidate + native[stop:]
    extract = (prefix + prelude + re.sub(tag_pattern, "nx_original", generic) +
               re.sub(tag_pattern, "nx_candidate", candidate))
    return tag, full, extract


def verify(out):
    require(platform.system() == "Darwin" and platform.machine() == "arm64",
            "the experiment only supports Apple Clang arm64/nanbox64")
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    commands = []

    def checked(cmd, label, **settings):
        commands.append(dict(label=label, argv=list(map(str, cmd)), env=settings))
        result = run(cmd, **settings)
        (out / f"{label}.log").write_text(result.stdout + result.stderr)
        return result

    witness = runpy.run_path(str(HERE / "vector-check.py"))
    suite = (SUITE / "bender/perf.ben").read_text()
    base = witness["source"](suite)
    expected = json.loads((HERE / "vector-check.json").read_text())
    require(sha(base) == expected["generated_source_sha256"], "parent witness source differs")
    tail = "(main)\n(os/exit 0)\n"
    require(base.endswith(tail), "unexpected witness driver entry")
    src = out / "mandel.ben"
    mandelperf = witness["fragment"](suite, "(defn mandelperf ", "# -----")
    src.write_text(base[:-len(tail)] + mandelperf + (HERE / "mandel-panel.ben").read_text())
    stage = out / "image"
    checked([VM, "--aot", src, "--native", "--no-auto-pgo", "-c", "-o", stage], "emit")
    image = out / "image.c"
    native_dir = out / "image-native"
    original = native_dir / "native.c"
    available = len((native_dir / "native-executors.txt").read_text().splitlines())
    init_report = f"native_init: available {available} frame executors\n"
    tag, candidate_text, extracted = rewrite(original.read_text())
    candidate = out / "candidate-native.c"
    candidate.write_text(candidate_text)
    (out / "mandel-extract.h").write_text(extracted)

    # Refuse both word and lowering changes; no discovery by function name.
    emitted = original.read_text()
    for bad in (emitted.replace("4294962716,1027};", "4294962716,1028};", 1),
                emitted.replace("NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(21,",
                                "NX_EDGE(); if (bender_native_poll(0)) NX_EXIT(21,", 1)):
        require(bad != emitted, "negative test must change the emitted C")
        try:
            rewrite(bad)
        except ValueError:
            pass
        else:
            raise ValueError("shape gate accepted modified C")

    gates = {
        "enabled": [],
        "no-opt-in": ["-UMANDEL_WITNESS_OPT_IN"],
        "auto-pgo": ["-UBENDER_NO_PGO"],
        "telemetry": ["-UBENDER_NATIVE_TELEMETRY", "-DBENDER_NATIVE_TELEMETRY=1"],
        "retire": ["-DBENDER_NATIVE_RETIRE_CENSUS=1"],
        "commit": ["-DBENDER_NATIVE_COMMIT_PROBE=1"],
        "site": ["-DBENDER_TTFX_SITE_PROFILE=1"],
        "opcode": ["-DBENDER_OPCODE_HISTOGRAM=1"],
        "no-interrupt": ["-DBENDER_NO_INTERPRETER_INTERRUPT=1"],
        "no-inline-boxing": ["-DBENDER_NATIVE_NO_INLINE_NANBOX=1"],
    }
    differential = {}
    for gate, disabled in gates.items():
        proof = out / f"proof-{gate}"
        checked(["clang", *FLAGS, "-ffp-model=strict", *OPT_IN, *disabled,
                 f"-DEXPECT_ACTIVE={int(gate == 'enabled')}", *INCLUDES,
                 "-iquote", ROOT / "src/core", "-I", out,
                 HERE / "mandel-register-check.c", LIB, "-lm", "-lpthread", "-o", proof],
                f"{gate}-compile")
        differential[gate] = checked([proof], f"{gate}-proof").stdout.strip()

    # One separate witness run proves the image really enters the region on
    # all 546 points; neither measured binary contains this hook.
    attested = out / "attested-native.c"
    attested.write_text("""#include <stdio.h>
static unsigned witness_entries;
#define MANDEL_WITNESS_ENTER() (++witness_entries)
__attribute__((destructor)) static void report_witness(void) {
    fprintf(stderr, "mandel-witness-hits=%u\\n", witness_entries);
}
""" + candidate_text)
    binaries = dict(original=original, candidate=candidate, attested=attested)
    for arm, native in binaries.items():
        checked(["clang", *FLAGS, *OPT_IN, "-DMANDEL_WITNESS_REQUIRE", "-DBENDER_AOT_NATIVE_INIT",
                 "-w", *INCLUDES, image, native, LIB, "-lm", "-lpthread", "-o", out / arm],
                f"{arm}-compile")
    expected_names = set(expected["sha256"])
    for arm, cmd in (("vm", [VM, src]), *((k, [out / k]) for k in binaries)):
        dest = out / f"{arm}-vectors"
        dest.mkdir()
        result = checked(cmd, f"{arm}-vectors", AOT_VECTOR_OUT=str(dest))
        require(set(p.name for p in dest.iterdir()) == expected_names, "wrong vector set")
        for name, digest in expected["sha256"].items():
            require(sha(dest / name) == digest, f"{arm}: vector mismatch in {name}")
        require(result.stdout == "", f"{arm}: unexpected verification output")
        explanation = "" if arm == "vm" else init_report
        if arm == "attested":
            explanation += "mandel-witness-hits=546\n"
        require(result.stderr == explanation,
                f"{arm}: unexpected activation report: {result.stderr!r}")
        if arm != "vm":
            for name in expected_names:
                require((dest / name).read_bytes() == (out / "vm-vectors" / name).read_bytes(),
                        f"{arm}: VM differs in {name}")
    checked(["julia", "--startup-file=no", "-t1", HERE / "vector-check.jl",
             SUITE / "julia/perf.jl", out / "candidate-vectors"], "julia-vectors")
    sum_result = checked([out / "attested"], "attested-timed-caller", AOT_MANDEL_MODE="sum")
    require(not sum_result.stdout and sum_result.stderr == init_report + "mandel-witness-hits=546\n",
            "expected full fast-path coverage through the timed mandelperf caller")
    for arm in ("original", "candidate"):
        checked(["otool", "-tvV", out / arm], f"{arm}-disassembly")

    receipt = dict(authorship="AI-authored benchmark-only register witness",
                   revision=run(["git", "rev-parse", "HEAD"]).stdout.strip(),
                   settings={**SETTINGS, "BENDER_TOOLS": "tools/"},
                   host=platform.platform(), model=run(["sysctl", "-n", "hw.model"]).stdout.strip(),
                   cpu=run(["sysctl", "-n", "machdep.cpu.brand_string"]).stdout.strip(),
                   clang=run(["clang", "--version"]).stdout.strip(),
                   julia=run(["julia", "--version"]).stdout.strip(), tag=tag,
                   init_report=init_report.strip(),
                   words=list(WORDS), executor_sha256=EXACT_EXECUTOR, prelude_sha256=PRELUDE,
                   shape_negative_tests=["word edit", "poll condition edit"],
                   differential=differential, mandel_witness_hits=546,
                   mandelperf_caller_hits=546, vector_sha256=expected["sha256"],
                   sha256={p.name: sha(p) for p in
                           (src, VM, LIB, image, original, candidate, *(out / k for k in binaries))})
    (out / "commands.json").write_text(json.dumps(commands, indent=2) + "\n")
    (out / "verify.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print("Exact shape, real-poll differential, 546 AOT hits, VM bytes and Julia witness passed.")


def panel(out):
    verify_receipt = json.loads((out / "verify.json").read_text())
    for arm in ("original", "candidate"):
        require(sha(out / arm) == verify_receipt["sha256"][arm], f"{arm} binary changed")
    arms = ("original", "candidate")
    receipt = dict(grids_per_sample=128, warmups=3, samples_per_launch=5, blocks=[],
                   binaries={a: verify_receipt["sha256"][a] for a in arms})
    for pair in range(6):
        order = arms if pair % 2 == 0 else arms[::-1]
        block = dict(order=order)
        for arm in order:
            load = os.getloadavg()[0]
            start = time.perf_counter()
            result = run([out / arm], AOT_MANDEL_MODE="panel")
            elapsed = time.perf_counter() - start
            rows = result.stdout.splitlines()
            require(len(rows) == 5 and result.stderr == verify_receipt["init_report"] + "\n",
                    f"{arm}: unexpected panel output")
            ms = []
            for row in rows:
                raw_s, check = row.split(",")
                seconds = float(raw_s)
                require(math.isfinite(seconds) and seconds > 0 and int(check) == 128 * 14791,
                        f"{arm}: invalid sample: {row}")
                ms.append(seconds * 1000 / 128)
            block[arm] = dict(ms_per_grid=ms, wall_s=elapsed, load_before=load,
                              load_after=os.getloadavg()[0])
        receipt["blocks"].append(block)
    medians = [{a: statistics.median(b[a]["ms_per_grid"]) for a in arms}
               for b in receipt["blocks"]]
    receipt["median_ms_per_grid"] = {a: statistics.median(b[a] for b in medians) for a in arms}
    receipt["paired_candidate_over_original"] = [b["candidate"] / b["original"] for b in medians]
    (out / "panel.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(receipt["median_ms_per_grid"], receipt["paired_candidate_over_original"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=["verify", "panel"])
    parser.add_argument("directory", type=Path, help="scratch directory")
    args = parser.parse_args()
    (verify if args.stage == "verify" else panel)(args.directory.resolve())
