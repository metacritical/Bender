"""AI-authored linked differential for the Stage 1 AOT physical backend.

Run from the checkout with Python 3, AArch64 macOS/Linux, Clang, and an
executor-enabled NANBOX64 build. The ARM64 fast path and edge scheduling
toggles are varied independently:
  BENDER_MACHINE_BUILD=build python3 test/wpo-aot-machine-arm64.py
"""

import json
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("BENDER_MACHINE_BUILD", ROOT / "build")).resolve()
COMPILER = BUILD / "bender"
SOURCE = ROOT / "test/fixtures/wpo-aot-machine.ben"
LIVE_SOURCE = ROOT / "test/fixtures/wpo-aot-live.ben"


def executor_ids(native):
    lines = (native.parent / "native-executors.txt").read_text().splitlines()
    return {function: ident for ident, function in (line.split(" ", 1) for line in lines)}


def check_rotate_edge(native, edge_moves):
    # The recoverable rotate's preheader swaps two FP homes on entry to the loop.
    # Check that exact edge, where the disabled path must save both old values.
    # AI-authored by OpenAI GPT-6.2 Sol Fast.
    label = f"Lnx_arm64_{executor_ids(native)['rotate']}_raw"
    code = native.read_text()
    start = f'"{label}_7:\\n"'
    end = f'"{label}_1:\\n"'
    _, found, rest = code.partition(start)
    assert found and end in rest, "missing physical rotate preheader"
    edge = [json.loads(line).strip() for line in rest.split(end, 1)[0].splitlines() if line.strip()]
    if edge_moves:
        expected = ["fmov x17, d21", "fmov d21, d19", "fmov d19, x17"]
    else:
        expected = [
            "fmov x16, d19", "str x16, [sp, #0]",
            "fmov x16, d21", "str x16, [sp, #8]",
            "ldr x16, [sp, #0]", "fmov d21, x16",
            "ldr x16, [sp, #8]", "fmov d19, x16",
        ]
    assert edge == expected, ("rotate preheader", edge_moves, edge)


def check(directory, optimized, edge_moves):
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    if optimized:
        env.update(BENDER_WPO_MACHINE_ARM64_FAST="1", BENDER_WPO_MACHINE_COPIES="1",
                   BENDER_WPO_MACHINE_NAN_CHAIN="1")
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_WPO_PGO="1", BENDER_WPO_AOT_MACHINE="1",
               BENDER_WPO_SITES="1", BENDER_JIT="off", BENDER_TIMESLICE="0",
               BENDER_WPO_ARM64_EDGE_MOVES="1" if edge_moves else "0",
               BENDER_NO_PROFILE="1", XDG_CACHE_HOME=str(directory / "cache"))

    def run(*args, **settings):
        result = subprocess.run(args, cwd=directory, stdin=subprocess.DEVNULL, capture_output=True,
                                timeout=180, env={**env, **settings})
        if result.returncode:
            raise RuntimeError((args, result.stdout.decode(), result.stderr.decode()))
        return result.stdout

    clang = os.environ.get("CC", "clang")
    flags = [clang, "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off",
             "-UNDEBUG", "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf"]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))]

    def generate(source, output, physical="1", **settings):
        run(COMPILER, "--aot", source, "--native", "--no-jit", "--no-auto-pgo",
            "--native-telemetry", "-c", "-o", output, BENDER_WPO_AOT_MACHINE_ARM64=physical,
            **settings)
        return output.with_name(output.name + "-native") / "native.c"

    def link(output, binary, native, *extra):
        run(*flags, *extra, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            output.with_suffix(".c"), native, *libs, "-o", binary)

    def compare(binary, n, hits, source=SOURCE, **settings):
        report = directory / "work.json"
        actual = run(binary, "--work-profile", report, str(n), **settings)
        expected = run(COMPILER, "--no-jit", source, str(n))
        assert actual == expected, (n, actual, expected)
        data = json.loads(report.with_suffix(".json.sites.json").read_text())
        assert data["dropped"] == data["truncated"] == 0
        actual = [(row["name"], row["pc"], row["machine_hits"], row["machine_misses"])
                  for row in data["sites"] if row["machine_hits"] or row["machine_misses"]]
        assert sorted(actual) == sorted((function, 0, *counts) for function, counts in hits.items())

    name = directory / "app"
    native = generate(SOURCE, name)
    generated = native.parent
    manifest = executor_ids(native)
    names = ("accumulate", "exchange", "divide-down")
    labels = re.findall(r'Lnx_arm64_(\d+)_raw:\\n', native.read_text())
    assert sorted(labels) == sorted(manifest[function] for function in names), labels
    assert ("b.vs Lnx_arm64_" in native.read_text()) == optimized
    define = "-D__arm64e__=1"
    assert b"Lnx_arm64_" not in run(*flags, define, "-E", native)

    live_native = generate(LIVE_SOURCE, directory / "live-edge", BENDER_WPO_AOT_RECOVERY="1",
                           BENDER_WPO_SCALAR="1")
    check_rotate_edge(live_native, edge_moves)

    link(name, name, native)
    normal = dict(zip(names, [(4, 1), (4, 0), (4, 4)]))
    compare(name, 0, normal)
    compare(name, 1, normal)  # The first exchange returns the opposite input.
    compare(name, 2, normal)  # The second exchange must recover the original signed zero.
    compare(name, 83, normal)
    compare(name, 65536, normal)
    compare(name, 65537, dict(zip(names, [(0, 5), (0, 4), (4, 4)])))
    compare(name, 83, dict(zip(names, [(0, 5), (0, 4), (0, 8)])), BENDER_TIMESLICE="1")

    fallback = directory / "fallback"
    link(name, fallback, native, define)
    compare(fallback, 83, normal)

    ident = manifest["divide-down"]
    probe = directory / "probe"
    run(*flags, "-iquote", ROOT / "src/core", "-I", generated,
        f"-DCODE=nx_{ident}_code", f"-DBODY=nx_machine_{ident}", f"-DRAW=nx_arm64_{ident}_body",
        ROOT / "test/wpo-aot-machine-arm64-guards.c", *libs, "-o", probe)
    run(probe)

    assert "Lnx_arm64_" not in generate(SOURCE, name, physical="0").read_text()

    # More FP arguments than the AAPCS64 register bank, with loop-carried
    # values simultaneously live, exercise the private spill frame.
    spill_source = directory / "spill.ben"
    spill = directory / "spill"
    arguments = [f"a{i}" for i in range(16)]
    variables = "\n".join(f"  (var {arg} {arg})" for arg in arguments)
    updates = "\n".join(f"    (set {arg} (+ {arg} {i}))" for i, arg in enumerate(arguments, 1))
    result = arguments[0]
    for argument in arguments[1:]:
        result = f"(+ {result} {argument})"
    values = " ".join(str(i) for i in range(len(arguments)))
    spill_source.write_text(f"(defn spill [n {' '.join(arguments)}]\n{variables}\n"
                            f"  (var i 0)\n  (while (< i n)\n{updates}\n"
                            f"    (set i (+ i 1)))\n  {result})\n"
                            f"(print (spill (scan-number ((dyn :args) 1)) {values}))\n")
    spill_native = generate(spill_source, spill)
    assert 'sub sp, sp, x17' in spill_native.read_text()
    link(spill, spill, spill_native)
    compare(spill, 11, {"spill": (1, 0)}, source=spill_source)
    print(f"AOT AArch64 (fast={int(optimized)}, edge moves={int(edge_moves)}): "
          "rotate preheader, native and C fallback parity, original return PC, poll and FP transaction passed")


if __name__ == "__main__":
    if platform.machine() not in ("arm64", "aarch64") or platform.system() not in ("Darwin", "Linux"):
        raise SystemExit("requires an AArch64 macOS/Linux host")
    for optimized in (False, True):
        for edge_moves in (False, True):
            with tempfile.TemporaryDirectory(dir=BUILD) as folder:
                check(Path(folder), optimized, edge_moves)
