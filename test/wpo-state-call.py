"""Require real captured call commits, independent of the usual edge path.
Run via make NATIVE_EXECUTORS=1 test-wpo-state on a binary64 native host.
AI-authored by OpenAI GPT-6.3 Astra.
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
    for key in ("BENDER_NATIVE_S1A", "BENDER_NATIVE_S1B"):
        target = work / key
        run(CLI, "--aot", GAME / "fasta.ben", "--native", "--no-auto-pgo", "--no-jit",
            "-c", "-o", target, BENDER_WPO_STATE_CHAIN="1", BENDER_WPO_STATE_REPEAT="1", **{key: "0"})
        code = (work / (key + "-native/native.c")).read_text()
        assert "nx_state_chain_" not in code and "nx_state_repeat_" not in code
        assert ("nx_state_call_" in code) == key.endswith("1B")
    repeated, gen, _ = compile_case("repeated", GAME / "fasta.ben", "gen-random",
                                    BENDER_WPO_STATE_CHAIN="1", BENDER_WPO_STATE_REPEAT="1")
    assert "nx_state_repeat_" in (gen / "native.c").read_text()
    for options in ({}, {"BENDER_GC_VERIFY": "1", "BENDER_HEAP_VERIFY": "1"},
                    {"BENDER_TIMESLICE": "1"}, {"BENDER_NATIVE_NO_CONTINUATION": "1"},
                    {"BENDER_NATIVE_S1B": "0"}, {"BENDER_NATIVE_FORCE_DEOPT": "1"}):
        result = run(repeated, "1000", **options)
        assert result.stdout == expected, (options, result.stdout[:100])
        counts, = re.findall(rb"^state-repeat batches=(\d+) pairs=(\d+)$", result.stderr, re.M)
        batches, pairs = map(int, counts)
        disabled = any(k.startswith("BENDER_NATIVE_") for k in options)
        assert ((not pairs and not batches) if disabled else (0 < batches < pairs <= 8000)), (counts, options)
        print("batch", options, batches, pairs)
    # Build the same closures in the interpreter and start at the real
    # caller's CALL. This also checks the dead slots after publication.
    source = (GAME / "fasta.ben").read_text().split("(defn main", 1)[0]
    fixture = "(do " + source + "\n[gen-random select-char emit-random out])"
    (work / "repeat.inc").write_text(json.dumps(fixture))
    def check_batch(folder, carry=0, counters=False):
        labels = {r.split()[1]: r.split()[0] for r in (folder / "native-executors.txt").read_text().splitlines()}
        code = (folder / "native.c").read_text()
        repeat, = re.findall(r"next = (nx_state_repeat_\d+_\d+)\(", code)
        assert ("nx_chain_consume_" in code) == bool(carry)
        if carry:
            body = code.split(" " + repeat + "(BenderFiber", 1)[1].split("abort_batch:", 1)[0]
            entry, loop = body.split("for (;;) {")
            step, commit = loop.split("if (!bender_native_state_chain_commit")
            assert "if (short_search) {" in step and "__builtin_ctz(mask)" in step
            assert entry.count("nx_state_u32(") == (1 if carry == 1 else 4) + 4 * counters
            assert ("nx_repeat_number(" not in step) == counters
            if counters:
                assert "nx_repeat_number(ctx.input->data[i])" in entry and ", validated);" in step
                for slot in (4, 5):
                    assert f"++counter_{slot};" in step
                    assert f"t[{slot}] = bender_wrap_number((double)counter_{slot});" in commit
            assert "nx_state_u32(" not in step and "nx_chain_consume_" in step
            assert ("UINT32_MAX" in step) == (carry == 2)
            assert "ctx.cells[4] = bender_wrap_number((double)cx4);" in commit
        run(*CC, *flags, "-UNDEBUG", "-I", folder, "-I", work, "-iquote", ROOT / "src/core",
             f"-DSTATE_CALL=nx_state_call_{labels['gen-random']}", f"-DSTATE_CODE=nx_{labels['gen-random']}_code",
             f"-DSTATE_CHAIN=nx_state_chain_{labels['select-char']}", f"-DCHAIN_CODE=nx_{labels['select-char']}_code",
             f"-DREPEAT_CODE=nx_{labels['emit-random']}_code", f"-DSTATE_REPEAT={repeat}", f"-DTEST_CARRY={carry}",
             f"-DTEST_COUNTERS={int(counters)}", ROOT / "test/c/wpo-state-call.c", lib, *LIBS, "-o", work / "repeat-linked")
        print(run(work / "repeat-linked").stdout.decode(), end="")

    check_batch(gen)
    for mode, counters in ((1, False), (2, False), (1, True), (2, True)):
        exe, folder, _ = compile_case(f"carry-{mode}-{int(counters)}", GAME / "fasta.ben", "gen-random",
                                      BENDER_WPO_STATE_CHAIN="1", BENDER_WPO_STATE_REPEAT="1",
                                      BENDER_WPO_STATE_COUNTERS=str(int(counters)),
                                      BENDER_WPO_STATE_INPUT=str(int(counters)),
                                      BENDER_WPO_STATE_FIRST_MATCH="1",
                                      BENDER_WPO_STATE_CARRY="1", BENDER_WPO_STATE_LITERALS=str(2 - mode))
        for opts in ({}, {"BENDER_GC_VERIFY": "1"}, {"BENDER_TIMESLICE": "1"}, {"BENDER_NATIVE_FORCE_DEOPT": "1"}):
            result = run(exe, "1000", **opts)
            assert result.stdout == expected
            counts, = re.findall(rb"^state-repeat batches=(\d+) pairs=(\d+)$", result.stderr, re.M)
            batches, pairs = map(int, counts)
            assert (batches == pairs == 0 if "BENDER_NATIVE_FORCE_DEOPT" in opts else 0 < batches < pairs <= 8000)
            print("carry", mode, opts, batches, pairs)
        check_batch(folder, mode, counters)
    # Consume the *old* cell while staging the next one, including at
    # batch boundaries. This producer needs no terminal division.
    previous = work / "previous.ben"
    previous.write_text("""(var cursor 0)
(defn advance []
  (def old cursor)
  (set cursor (% (+ cursor 1) 7))
  old)
(defn choose [limits chars]
  (def value (advance))
  (var i 0)
  (def n (length limits))
  (while (and (< i n) (not (< value (limits i)))) (++ i))
  (if (= i n) (chars (- n 1)) (chars i)))
(defn collect [limits chars n]
  (def bytes (buffer/new n))
  (for i 0 n (buffer/push-byte bytes (choose limits chars)))
  (print bytes ":" cursor))
(collect @[1 2 3 4 5 6 7] "abcdefg" 131)
""")
    image, folder, _ = compile_case("prior-value", previous, "advance",
                                    BENDER_WPO_STATE_CHAIN="1", BENDER_WPO_STATE_REPEAT="1",
                                    BENDER_WPO_STATE_FIRST_MATCH="1",
                                    BENDER_WPO_STATE_CARRY="1")
    assert "nx_chain_consume_" in (folder / "native.c").read_text()
    assert "if (short_search) {" in (folder / "native.c").read_text()
    want = b"abcdefg" * 18 + b"abcde:5\n"
    assert run(CLI, "--no-jit", previous).stdout == want
    for forced in ("0", "1"):
        r = run(image, BENDER_NATIVE_FORCE_DEOPT=forced)
        assert r.stdout == want, r.stdout
        counts, = re.findall(rb"^state-repeat batches=(\d+) pairs=(\d+)$", r.stderr, re.M)
        batches, pairs = map(int, counts)
        assert (batches == pairs == 0 if forced == "1" else 2 < batches < pairs == 131), counts
    print("PASS carried state: consume the old value and publish the new one across batches")
    # Per-definition telemetry needs the original calls and commits.
    run(*CC, *flags, "-UBENDER_NATIVE_TELEMETRY", "-DBENDER_NATIVE_TELEMETRY=1", "-E", gen / "native.c",
        "-o", work / "telemetry.i")
    assert "nx_state_call_" not in (work / "telemetry.i").read_text()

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
