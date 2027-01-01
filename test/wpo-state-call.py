"""Require real captured call commits, independent of the usual edge path.
Run via make NATIVE_EXECUTORS=1 test-wpo-state on a binary64 native host.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
CLI = BUILD / "bender"
GAME = ROOT / "bench/benchmarksgame"
CC = shlex.split(os.getenv("CC", "cc"))
LIBS = shlex.split(os.getenv("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(LC_ALL="C", XDG_CACHE_HOME=str(work / "cache"), BENDER_TOOLS=str(ROOT / "tools"),
               BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1", BENDER_JIT="off", BENDER_CODEGEN_SUPEROPS="1",
               BENDER_QUANTUM_REFILL="0", BENDER_TIMESLICE="0", BENDER_SHARED_STACKS="0",
               BENDER_WPO_STATE="1", BENDER_WPO_STATE_U32="1", BENDER_WPO_UNBOXED="1",
               BENDER_WPO_STATE_LITERALS="1", BENDER_WPO_STATE_CALL="1")

    def run(*args, **settings):
        r = subprocess.run(args, cwd=work, env={**env, **settings}, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=180)
        if r.returncode:
            raise RuntimeError((args, r.returncode, r.stdout[-500:], r.stderr[-2000:]))
        return r

    flags = ["-O3", "-std=c99", "-fwrapv", "-ffp-contract=off", "-fno-fast-math",
             "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_WPO_STATE_CALL_PROBE",
             "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf"]
    lib = BUILD / "libbender.a"
    probe = re.compile(rb"^state-call commits=(\d+)$", re.M)

    def compile_case(label, source, leaf, **opts):
        image = work / label
        generated = work / (label + "-native")
        run(CLI, "--aot", source, "--native", "--no-auto-pgo", "--no-jit", "-c", "-o", image, **opts)
        rows = (generated / "native-executors.txt").read_text().splitlines()
        ident, = [s.split()[0] for s in rows if s.split()[1] == leaf]
        native = generated / "native.c"
        assert f"nx_state_call_{ident}(f, nxcallee_," in native.read_text()
        run(*CC, *flags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            image.with_suffix(".c"), native, lib, *LIBS, "-o", image)
        return image, generated, ident

    def compare(cmd, expected, want, **opts):
        r = run(*cmd, **opts)
        assert r.stdout == expected, (cmd, opts, r.stdout[:96])
        count, = map(int, probe.findall(r.stderr))
        assert (count > 0 if want == "positive" else count == want), (cmd, opts, count)
        return count

    image, generated, ident = compile_case("fasta", GAME / "fasta.ben", "gen-random")
    args = [image, "1000"]
    expected = (GAME / "expected/fasta.1000.out").read_bytes()
    hits = compare(args, expected, "positive")
    assert 7900 <= hits <= 8000
    compare(args, expected, "positive", BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
    for key, value in (("BENDER_NATIVE_FORCE_DEOPT", "1"), ("BENDER_NATIVE_NO_CONTINUATION", "1"),
                       ("BENDER_NATIVE_S1A", "0")):
        compare(args, expected, 0, **{key: value})
    print(f"FASTA: {hits} frameless commits; forced fallback and GC outputs match")
    run(*CC, *flags, "-UNDEBUG", "-I", generated, "-iquote", ROOT / "src/core",
        f"-DSTATE_CALL=nx_state_call_{ident}", f"-DSTATE_CODE=nx_{ident}_code",
        ROOT / "test/c/wpo-state-call.c", lib, *LIBS, "-o", work / "linked")
    print(run(work / "linked").stdout.decode(), end="")

    combined, gen, _ = compile_case("combined", GAME / "fasta.ben", "gen-random", BENDER_WPO_STATE_CHAIN="1")
    assert "nx_state_chain_" in (gen / "native.c").read_text()
    for options, enabled in [({}, True), ({"BENDER_GC_VERIFY":"1","BENDER_HEAP_VERIFY":"1"}, True),
                             ({"BENDER_TIMESLICE":"1"}, True), ({"BENDER_NATIVE_NO_CONTINUATION":"1"}, False),
                             ({"BENDER_NATIVE_FORCE_DEOPT":"1"}, False), ({"BENDER_NATIVE_S1B":"0"}, False)]:
        result = run(combined, "1000", **options)
        assert result.stdout == expected
        count, = map(int, re.findall(rb"^state-chain commits=(\d+)$", result.stderr, re.M))
        assert (0 < count <= 8000 if enabled else count == 0), (count, options)
        print("producer/consumer",options,"commits",count)
    labels = {row.split()[1]:row.split()[0] for row in (gen / "native-executors.txt").read_text().splitlines()}
    leaf, parent = labels["gen-random"], labels["select-char"]
    run(*CC, *flags, "-UNDEBUG", "-I", gen, "-iquote", ROOT / "src/core",
        f"-DSTATE_CALL=nx_state_call_{leaf}", f"-DSTATE_CODE=nx_{leaf}_code",
        f"-DSTATE_CHAIN=nx_state_chain_{parent}", f"-DCHAIN_CODE=nx_{parent}_code",
        ROOT / "test/c/wpo-state-call.c", lib, *LIBS, "-o", work / "chain-linked")
    print(run(work / "chain-linked").stdout.decode(), end="")

    # A bad denominator is encountered *after* the speculative SETU. Every
    # iteration must increment once, even when replay takes the real call.
    source = work / "counter.ben"
    source.write_text("""(var counter 0)
(var divisor 3)
(defn count-next [] (+= counter 1) (/ counter divisor))
(defn drive [n]
  (var total 0)
  (for i 0 n (+= total (count-next)))
  total)
(set divisor (scan-number (get (dyn :args) 1)))
(print (drive 2000) ":" counter)
(when-let [entry (get (curenv) 'executor-global-stats)]
  (def get-stats (if (function? entry) entry (entry :value)))
  (def gs (get-stats))
  (eprint "state-edges total=" (+ (gs 6) (gs 9)) " native=" (gs 6)))
""")
    image, _, _ = compile_case("counter", source, "count-next", BENDER_WPO_STATE_LITERALS="0")
    for val, want in (("3", "positive"), ("2.5", 0), ("-1", 0)):
        oracle = run(CLI, "--no-jit", source, val, BENDER_NATIVE_EXECUTORS="0")
        assert oracle.stdout.endswith(b":2000\n")
        compare([image, val], oracle.stdout, want)
    totals = []
    for disabled in (False, True):
        result = run(image, "3", **({"BENDER_NATIVE_NO_CONTINUATION": "1"} if disabled else {}))
        (total, native), = re.findall(rb"state-edges total=(\d+) native=(\d+)", result.stderr)
        totals.append(int(total))
        assert (int(native) == 0 if disabled else int(native) >= 2000)
    assert totals[0] == totals[1] >= 2000, totals
    print("PASS late denominator refusals: no duplicate or lost stores")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("requires Python assertions")
    if platform.system() not in ("Darwin", "Linux") or platform.machine() not in ("aarch64", "arm64", "x86_64"):
        print("SKIP captured-call execution: requires ARM64 or x86-64 macOS/Linux")
    else:
        with tempfile.TemporaryDirectory(dir=BUILD, prefix="state-call-") as folder:
            check(Path(folder))
