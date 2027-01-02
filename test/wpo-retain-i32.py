"""Check actual retained calls, disjointness, late exits and publication.
AI-authored by OpenAI GPT-6.3 Astra. Run make NATIVE_EXECUTORS=1 test-wpo-retain-i32.
"""
from pathlib import Path
import os
import platform
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
CLI = BUILD / "bender"
GAME = ROOT / "bench/benchmarksgame"
COUNTS = re.compile(rb"^wpo-retained regions=(\d+) calls=(\d+)$", re.M)
BATCHES = re.compile(rb"^wpo-retained updates=(\d+) shifts=(\d+)$", re.M)
PACKED = re.compile(rb"^wpo-retained packed=(\d+)$", re.M)
WINDOWS = re.compile(rb"^wpo-retained windows=(\d+)$", re.M)
ROTATIONS = re.compile(rb"^wpo-retained rotations=(\d+)$", re.M)
PROGRAM = """(defn adjust [dest src]
  (def n (length dest))
  (for i 0 n (put dest i (src i)))
  (def k 0)
  (put dest k (+ (dest 0) 1))
  (def result (dest 0))
  result)
(defn process [dst src n value]
  (var sum 0)
  (for i 0 n
    (+= sum (adjust dst src))
    (put src 0 value))
  sum)
(def args (dyn :args))
(def length-arg (scan-number (args 1)))
(def input (array/new-filled length-arg 9))
(def output (if (= "alias" (args 2)) input (array/new-filled length-arg nil)))
(def v (scan-number (args 3)))
(print (process output input 17 v))
(print (string/format "%q %q" input output))
"""


def qualify(work):
    env = {k:v for k,v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(work / "cache"),
               BENDER_JIT="off", BENDER_NATIVE_EXECUTORS="1", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
               BENDER_CODEGEN_SUPEROPS="1", BENDER_SHARED_STACKS="0", BENDER_TIMESLICE="0",
               BENDER_QUANTUM_REFILL="0", BENDER_NATIVE_S1A="1", BENDER_NATIVE_PRIVATE_CALLS="0",
               BENDER_NATIVE_LOOP_STRIPS="0", BENDER_NATIVE_SCALAR_STRIPS="0",
               BENDER_WPO_UNBOXED="1", BENDER_WPO_I32_WRITERS="1", BENDER_WPO_I32_FORWARD="1",
               BENDER_WPO_I32_ENTRY="1", BENDER_WPO_I32_EXACT="1", BENDER_WPO_I32_RETAIN="1")

    def run(*argv, **opts):
        p = subprocess.run(argv, cwd=work, env={**env, **opts}, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=180)
        if p.returncode:
            raise RuntimeError((argv, p.returncode, p.stdout[-500:], p.stderr[-2200:]))
        return p

    def compile_program(name, source, barrier=False, bounds=False, banks=False, traces=False, ahead=False):
        image = work / name
        native = work / (name + "-native/native.c")
        if not barrier:
            run(CLI, "--aot", source, "--native", "--no-auto-pgo", "--no-jit", "-c", "-o", image,
                 BENDER_WPO_I32_BOUNDS="1" if bounds else "0",
                 BENDER_WPO_I32_PACKED_BANKS="1" if banks else "0",
                 BENDER_WPO_I32_ROTATION_TRACES="1" if traces else "0",
                 BENDER_WPO_I32_LOOKAHEAD="1" if ahead else "0")
        if bounds:
            assert "int32_t idx_" in native.read_text() and "/* WPO i32 induction bounds */" in native.read_text()
        assert re.search(r"next = nx_retain_\d+_\d+\(", native.read_text())
        cc = shlex.split(os.environ.get("CC", "cc"))
        libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))
        runtime = []
        if barrier:
            runtime = [work / "barrier.o"]
            run(*cc, "-std=c99", "-w", "-O0", "-ffp-contract=off", "-DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=1",
                "-I", ROOT / "src/include", "-I", ROOT / "src/conf", "-I", BUILD,
                "-c", BUILD / "c/bender.c", "-o", *runtime)
        target = work / (name + "-barrier") if barrier else image
        run(*cc, "-O3", "-fwrapv", "-ffp-contract=off", "-fno-fast-math", "-DBENDER_NATIVE_TELEMETRY=0",
            "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1", "-DBENDER_WPO_UNBOXED_PROBE",
            "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf", image.with_suffix(".c"),
            native, *runtime, BUILD / "libbender.a", *libs, "-o", target)
        return target

    def compare(image, args, oracle, **opts):
        p = run(image, *args, **opts)
        assert p.stdout == oracle, (args, opts, p.stdout[:160], oracle[:160])
        counts, = COUNTS.findall(p.stderr)
        return tuple(map(int, counts))

    fixture = work / "case.ben"
    fixture.write_text(PROGRAM)
    sample = compile_program("sample", fixture)
    indexed = PROGRAM.replace("(var sum 0)", "(var sum 0) (var j value)").replace(
        "(put src 0 value)", "(if (< j 0) (-- j) (++ j)) (when (and (> j -1) (< j 3)) (set j (src j)))")
    variant = work / "indexed.ben"
    variant.write_text(indexed)
    compile_program("indexed", variant, bounds=True)
    def check_linked(name, program, flags, caller="process", leaf="adjust"):
        gen = work / (name + "-native")
        defs = {v[1]: v[0] for v in (s.split() for s in (gen / "native-executors.txt").read_text().splitlines())}
        run(*shlex.split(os.environ.get("CC", "cc")), "-O3", "-fwrapv", "-ffp-contract=off", *flags,
            "-fno-fast-math", "-UNDEBUG", "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_WPO_UNBOXED_PROBE",
             f"-DCALLER=nx_{defs[caller]}_code", f"-DLEAF=nx_{defs[leaf]}_code",
             f"-DREVERSE_WRITER=nx_wpo_unboxed_{defs[leaf]}_retained",
            "-I", gen, "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
            "-iquote", ROOT / "src/core", ROOT / "test/c/wpo-retain-i32.c", BUILD / "libbender.a",
            *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread")), "-o", work / "linked")
        source = "(do " + program + f"[{caller} {leaf}])"
        print(run(work / "linked", source).stdout.decode(), end="")
        if not flags:
            print(run(work / "linked", source, BENDER_NATIVE_NO_CONTINUATION="1").stdout.decode(), end="")
    check_linked("sample", PROGRAM.split("(def args")[0], [])
    check_linked("indexed", indexed.split("(def args")[0], ["-DINDICES"])
    check_linked("indexed", indexed.split("(def args")[0], ["-DINDICES", "-DREFUSE_VIEW"])
    for n,kind,value,want in [(3,"plain","10",17), (128,"plain","-17",17), (129,"plain","3",0),
                              (5,"alias","3",0), (3,"plain","2147483647",1), (3,"plain","0.25",1)]:
        args = [str(n), kind, value]
        oracle = run(CLI, "--no-jit", fixture, *args, BENDER_NATIVE_EXECUTORS="0").stdout
        regions,hits = compare(sample,args,oracle)
        if not want:
            assert (regions,hits) == (0,0), (args,regions,hits)
        assert hits == want and (want != 17 or regions == 1), (args,regions,hits)
        assert compare(sample,args,oracle,BENDER_NATIVE_FORCE_DEOPT="1") == (0,0)
        print("writer", *args, "commits", hits)
    image = compile_program("permutation",GAME / "fannkuch.ben")
    args = ["7"]
    oracle = run(CLI, "--no-jit", GAME / "fannkuch.ben", *args, BENDER_NATIVE_EXECUTORS="0").stdout
    regions,hits = compare(image, args, oracle)
    assert 0 < regions < hits <= 5040 and hits >= 4900, (regions,hits)
    for key in ("BENDER_NATIVE_FORCE_DEOPT", "BENDER_NATIVE_NO_CONTINUATION"):
        assert compare(image,args,oracle,**{key:"1"}) == (0,0)
    for opts in [dict(BENDER_GC_VERIFY="1",BENDER_HEAP_VERIFY="1"), dict(BENDER_TIMESLICE="1")]:
        seen, done = compare(image,args,oracle,**opts)
        assert 0 < seen <= done <= 5040, (opts,seen,done)
        print("permutation",opts,"regions",seen,"commits",done)
    strict = compile_program("permutation", GAME / "fannkuch.ben", barrier=True)
    assert compare(strict,args,oracle) == (0,0)
    bounded = compile_program("bounded", GAME / "fannkuch.ben", bounds=True)
    code = (work / "bounded-native/native.c").read_text()
    assert code.count("/* WPO retained index interval */") == 1
    for marker in ("Retained forward shift", "Retained integer update and reload"):
        assert code.count(marker) == 1
        assert marker not in (work / "permutation-native/native.c").read_text()
    probe = run(bounded, "7")
    (updates, shifts), = BATCHES.findall(probe.stderr)
    assert int(updates) > 4900 and int(shifts) > 4900, (updates, shifts)
    assert int(WINDOWS.findall(probe.stderr)[0]) == int(COUNTS.findall(probe.stderr)[0][1])
    assert "allowance = NX_RETAIN_ROOM(64)" in code
    assert code.count("borrowed = bender_native_poll_cache_view(cache)") == 1
    caller = code.split("borrowed = bender_native_poll_cache_view(cache)")[1].split("bender_native_retained_account")[0]
    assert "poll_room_cached" not in caller and "poll_consume_cached" not in caller
    assert "NX_RETAIN_CONSUME(ticks)" in caller and "NX_RETAIN_CONSUME(used)" in caller
    assert "bender_native_is_not_cfun(bender_unwrap_cfunction(d->constants[" in code
    assert "memcpy(frame, local, sizeof local)" in code
    assert "Packed interval reversal" in code and "vqtbx1q_u8" in code
    assert "vdupq_laneq_u8(lanes, 0)" in code
    packed = int(PACKED.findall(probe.stderr)[0])
    assert packed == 0 or packed == int(COUNTS.findall(probe.stderr)[0][1])
    if platform.system() == "Darwin" and platform.machine() == "arm64" and packed:
        assembly = run("objdump", "-d", bounded).stdout
        assert re.search(rb"\btbx\.(?:16b|8b)\b", assembly)
    for settings in ({"BENDER_GC_VERIFY":"1", "BENDER_HEAP_VERIFY":"1"}, {"BENDER_TIMESLICE":"1"}):
        seen, done = compare(bounded, args, oracle, **settings)
        assert 0 < seen <= done <= 5040, (settings, seen, done)
    print("permutation: packed calls", packed)
    # Preserve the pre-loop value through the intervening array updates.
    # AI-authored by OpenAI GPT-6.3 Astra.
    assert "temp_37 = decoded[index];" in code
    assert "s[12] = bender_wrap_integer(temp_37);" in code
    assert "value = temp_37;" in code.split("r46: resume = 46;",1)[1].split("goto r47;",1)[0]
    region = code.split("/* WPO retained index interval */")[1].split("if (++edges > 4096)")[0]
    assert region.count("->count") == 1 and " >= " in region
    assert "__builtin_add_overflow" not in region and "NX_RETAIN_ROOM" in region
    assert "WPO retained index interval" not in (work / "permutation-native/native.c").read_text()
    for n in ("3", "7", "8"):
        expected = run(CLI, "--no-jit", GAME / "fannkuch.ben", n, BENDER_NATIVE_EXECUTORS="0").stdout
        _, hits_with_bounds = compare(bounded,[n],expected)
        assert hits_with_bounds > 0, n
        assert compare(bounded,[n],expected,BENDER_NATIVE_FORCE_DEOPT="1") == (0,0)
    print("permutation: regions",regions,"commits",hits,"full-barrier fallback passed")

    # A separate source and a nonzero rotation start exercise both
    # materialization and the one-way scalar exit. AI-authored by OpenAI GPT-6.3 Astra.
    assert "Retained packed banks:" not in code
    vectors = compile_program("vectors", GAME / "fannkuch.ben", bounds=True, banks=True)
    code = (work / "vectors-native/native.c").read_text()
    assert "Retained packed banks:" in code and "vqtbl1q_u8(source, order)" in code
    assert "Packed copy: all source bytes already in lanes." in code
    assert "source, &staged) || !NX_RETAIN_ROOM(ticks)" in code
    for opts in ({}, {"BENDER_TIMESLICE": "1", "BENDER_QUANTUM_REFILL": "0"},
                 {"BENDER_NATIVE_FORCE_DEOPT": "1"}, {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
        r = run(vectors, "7", **opts)
        assert r.stdout == oracle
        rotations = int(ROTATIONS.findall(r.stderr)[0])
        if not opts and packed:
            assert rotations == int(shifts)
        if "BENDER_NATIVE_FORCE_DEOPT" in opts:
            assert rotations == 0
    # Compare two versions of the same emitted region in one process,
    # reusing the same array addresses and function objects in both.
    # AI-authored by OpenAI GPT-6.3 Astra.
    assert "Composed rotation paths:" not in code
    source = GAME / "fannkuch.ben"
    assert "Independent packed writers:" not in code
    traced = compile_program("traced", source, bounds=True, banks=True, traces=True, ahead=True)
    for opts in ({}, {"BENDER_TIMESLICE": "1"}, {"BENDER_NATIVE_FORCE_DEOPT": "1"},
                 {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
        r = run(traced, "7", **opts)
        assert r.stdout == oracle
        hits = int(re.search(rb"wpo-retained traces=(\d+)", r.stderr)[1])
        tries, reused = map(int, re.search(rb"predictions=(\d+) hits=(\d+)", r.stderr).groups())
        if not opts and packed:
            assert hits > 4400, hits
            assert 2400 < reused <= tries <= 5040, (reused, tries)
        if "BENDER_NATIVE_FORCE_DEOPT" in opts:
            assert not (hits or tries or reused)
    path = work / "traced-native/native.c"
    text = path.read_text()
    assert text.count("Independent packed writers:") == 1
    assert text.count("++nx_retained_traces;") == 3
    for cost, edges in ((9, 3), (19, 7), (31, 12)):
        assert f"edges + {edges} <= 4096 && allowance - used >= {cost}" in text
    match = re.search(r"^NX_WPO_UNBOXED_NOINLINE static int32_t (nx_retain_\d+_18)\(.*?^}", text, re.M | re.S)
    original = match[0].replace(match[1], "control_region").replace("#ifndef BENDER_RETAIN_NO_TRACES", "#if 0")
    original = original.replace("#ifndef BENDER_RETAIN_NO_LOOKAHEAD", "#if 0")
    path.write_text(text[:match.start()] + original + "\n" + text[match.start():])
    for extra in ([], ["-DBENDER_RETAIN_NO_WINDOW"], ["-DBENDER_RETAIN_NO_LOOKAHEAD"],
                  ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]):
        check_linked("traced", source.read_text().split("(defn main")[0],
                     ["-DTRACE_REGION=" + match[1], *extra], "fannkuch-core", "count-flips")
    # Deliberately predict a different permutation. Full-vector identity
    # is the only basis for reuse. AI-authored by OpenAI GPT-6.3 Astra.
    emitted = path.read_text()
    needle = "pending.expected = vqtbl1q_u8(source, mask);"
    assert emitted.count(needle) == 2
    path.write_text(emitted.replace(needle, "pending.expected = source;"))
    check_linked("traced", source.read_text().split("(defn main")[0],
                 ["-DTRACE_REGION=" + match[1], "-DWRONG_PREDICTION"], "fannkuch-core", "count-flips")
    rotation = work / "rotation.ben"
    rotation.write_text("""(defn adjust [dst src]
  (def n (length dst))
  (for i 0 n (put dst i (src i)))
  (var i 0) (var j (dst 0))
  (while (< i j)
    (def t (dst i)) (put dst i (dst j)) (put dst j t) (++ i) (-- j))
  (def v (dst 0)) v)
(defn process [dst src limit]
  (var total 0) (var i 0)
  (for pass 0 3
    (+= total (adjust dst src))
    (def old (src 1))
    (set i 1)
    (while (< i limit)
      (put src i (src (+ i 1)))
      (++ i))
    (put src limit old))
  total)
(print (process @[0 0 0 0] @[3 0 1 2] 3))
""")
    compile_program("rotation", rotation, bounds=True, banks=True)
    assert "Retained packed banks:" in (work / "rotation-native/native.c").read_text()
    for extra in ([], ["-DBENDER_RETAIN_SCALAR"]):
        check_linked("rotation", rotation.read_text().split("(print (process")[0], ["-DROTATION", *extra])

    # An independent interval, arbitrary bytes, and both induction values
    # in the return expression. AI-authored by OpenAI GPT-6.3 Astra.
    reverse = work / "reverse.ben"
    reverse.write_text("""(defn adjust [dst src]
  (def n (length dst))
  (for i 0 n (put dst i (src i)))
  (var i (src 0))
  (var j (src 1))
  (while (< i j)
    (def t (dst i))
    (put dst i (dst j))
    (put dst j t)
    (++ i)
    (-- j))
  (- (+ i (dst 0)) j))
(defn process [dst src n value k]
  (var sum 0)
  (for i 0 n
    (+= sum (adjust dst src))
    (put src k value))
  sum)
(def args (dyn :args))
(def n (scan-number (args 1)))
(def src (array/new-filled n 9))
(def dst (array/new-filled n nil))
(print (process dst src 17 (scan-number (args 2)) 0))
(print (string/format "%q %q" src dst))
""")
    reverse_image = compile_program("reverse", reverse, bounds=True)
    original = (work / "reverse-native/native.c").read_text()
    assert "Packed interval reversal" in original and "vdupq_laneq_u8(lanes," not in original
    for flags in (["-DREVERSE_INTERVAL"], ["-DREVERSE_INTERVAL", "-DBENDER_RETAIN_SCALAR"]):
        check_linked("reverse", reverse.read_text().split("(def args")[0], flags)
    # Read the high endpoint from the newly copied destination. Exercise
    # a nonzero lane and a lower endpoint that need not be zero.
    # AI-authored by OpenAI GPT-6.3 Astra.
    lane = work / "lane.ben"
    lane.write_text(reverse.read_text().replace("(var j (src 1))", "(var j (dst 1))"))
    compile_program("lane", lane, bounds=True)
    assert "vdupq_laneq_u8(lanes, 1)" in (work / "lane-native/native.c").read_text()
    for extra in ([], ["-DBENDER_RETAIN_SCALAR_ENDPOINT"]):
        check_linked("lane", lane.read_text().split("(def args")[0],
                     ["-DREVERSE_INTERVAL", "-DDEST_ENDPOINT", *extra])
    for v in ("0", "3", "9", "256", "-0.0", "9.25"):
        args = ["11", v]
        expected = run(CLI, "--no-jit", reverse, *args, BENDER_NATIVE_EXECUTORS="0").stdout
        for options in ({}, {"BENDER_NATIVE_FORCE_DEOPT":"1"}, {"BENDER_TIMESLICE":"1"},
                        {"BENDER_HEAP_VERIFY":"1", "BENDER_GC_VERIFY":"1"}):
            compare(reverse_image, args, expected, **options)

    # At capacity, a strict i < end test protects dst[i] but not src[i+1].
    # Preserve all earlier stores on refusal and resume at the loop header.
    shift = work / "shift.ben"
    shift.write_text(PROGRAM.split("(defn process")[0] + """
(defn process [dst src limit]
  (var sum 0)
  (var i 0)
  (for pass 0 3
    (+= sum (adjust dst src))
    (set i 0)
    (while (< i limit)
      (put dst i (src (+ i 1)))
      (++ i))
    (when (< limit 0) (put dst limit 1)))
  sum)
(def src @[3 4 5 6])
(def dst @[0 0 0 0])
(def n (scan-number (get (dyn :args) 1)))
(print (process dst src n))
(print (string/format "%q %q" src dst))
""")
    shifted = compile_program("shifted", shift, bounds=True)
    code = (work / "shifted-native/native.c").read_text()
    assert "WPO retained index interval" in code and "Retained forward shift" in code
    check_linked("shifted", shift.read_text().split("(def src ")[0], ["-DINTERVAL"])
    for n in ("0", "1", "3", "1.5"):
        oracle = run(CLI, "--no-jit", shift, n, BENDER_NATIVE_EXECUTORS="0").stdout
        _, done = compare(shifted, [n], oracle)
        if n in ("0", "1", "3"):
            assert done == 3, (n, done)
        else:
            assert done == 0
        assert compare(shifted, [n], oracle, BENDER_NATIVE_FORCE_DEOPT="1") == (0, 0)
    negative = work / "negative.ben"
    negative.write_text(shift.read_text().replace("(set i 0)", "(set i -1)"))
    backwards = compile_program("negative-start", negative, bounds=True)
    assert "WPO retained index interval" in (work / "negative-start-native/native.c").read_text()
    for fixture, image, n in [(shift, shifted, k) for k in ("-1", "4", "5", "2147483647")] + [
            (negative, backwards, "1")]:
        failures = []
        for cmd, overrides, calls in [([CLI, "--no-jit", fixture], {"BENDER_NATIVE_EXECUTORS": "0"}, None),
                                      ([image], {}, 1), ([image], {"BENDER_NATIVE_FORCE_DEOPT": "1"}, 0)]:
            r = subprocess.run([*cmd, n], cwd=work, env={**env, **overrides}, capture_output=True,
                               stdin=subprocess.DEVNULL, timeout=180)
            assert r.returncode == 1 and not r.stdout and b"expected integer key" in r.stderr, (n, r)
            failures.append(r.stderr.splitlines()[:2])
            if calls is not None:
                (_, seen), = COUNTS.findall(r.stderr)
                assert int(seen) == calls, (n, seen)
        assert failures[0] == failures[1] == failures[2], failures
    print("retained intervals: exclusive stores, inclusive reads and recovery passed")

    # Use a separate boxed array, including non-integers which must reach
    # the scalar path. AI-authored by OpenAI GPT-6.3 Astra.
    update = work / "update.ben"
    update.write_text(PROGRAM.split("(defn process")[0] + """
(defn process [dst src aux key]
  (var total 0)
  (for pass 0 3
    (+= total (adjust dst src))
    (put aux key (- (aux key) 1))
    (when (> (aux key) 0) (++ total)))
  total)
(def aux @[(scan-number (get (dyn :args) 1))])
(print (process @[0 0 0] @[9 10 11] aux 0))
(print (string/format "%q" aux))
""")
    for direction, operation in [("decrement", "-"), ("increment", "+")]:
        fixture = work / (direction + ".ben")
        fixture.write_text(update.read_text().replace("(- (aux key)", f"({operation} (aux key)"))
        image = compile_program(direction, fixture, bounds=True)
        assert "Retained integer update and reload" in (work / (direction + "-native/native.c")).read_text()
        if operation == "-":
            check_linked(direction, fixture.read_text().split("(def aux ")[0], ["-DUPDATE_CELL"])
        for text in ("0", "1", "-1", "0.25", "2147483647", "-2147483648"):
            expected = run(CLI, "--no-jit", fixture, text, BENDER_NATIVE_EXECUTORS="0").stdout
            p = run(image, text)
            assert p.stdout == expected
            count = int(BATCHES.findall(p.stderr)[0][0])
            overflow = text == ("2147483647" if operation == "+" else "-2147483648")
            assert count == (0 if overflow or text == "0.25" else 3), (direction, text, count)
            assert compare(image, [text], expected, BENDER_NATIVE_FORCE_DEOPT="1") == (0, 0)

    # Leave three unpaid polls before a shift that can span a window.
    # AI-authored by OpenAI GPT-6.3 Astra.
    crossing = work / "crossing.ben"
    crossing.write_text(PROGRAM.split("(defn process")[0] + """
(defn process [dst src aux key limit]
  (var total 0)
  (var i 0)
  (for pass 0 2
    (+= total (adjust dst src))
    (put aux key (- (aux key) 1))
    (when (> (aux key) 0) (++ total))
    (+= total (src 0))
    (set i 0)
    (while (< i limit)
      (put src i (src (+ i 1)))
      (++ i))
    (when (< limit 0) (put src limit 1)))
  total)
(print (process @[0 0 0] @[9 10 11 12] @[3] 0 3))
""")
    compile_program("crossing", crossing, bounds=True)
    body = (work / "crossing-native/native.c").read_text()
    assert "Retained forward shift" in body and "Retained integer update and reload" in body
    # Repeat the exact interruption oracle with cache lookup at each
    # operation, without a window and with the runtime poll helpers.
    # AI-authored by OpenAI GPT-6.3 Astra.
    for extra in ([], ["-DBENDER_RETAIN_CACHED_POLLS"], ["-DBENDER_RETAIN_NO_WINDOW"],
                  ["-DBENDER_RETAIN_CACHED_POLLS", "-DREFUSE_VIEW"]):
        check_linked("crossing", crossing.read_text().split("(print (process")[0], ["-DWINDOW_SHIFT", *extra])

    # One read feeds two stores across a diamond and a second polled read.
    # Mutating the original array must leave the loaded scalar unchanged.
    # AI-authored by OpenAI GPT-6.3 Astra.
    saved = work / "saved.ben"
    saved.write_text(PROGRAM.split("(defn process")[0] + """
(defn process [dst src n]
  (var sum 0)
  (for pass 0 3
    (+= sum (adjust dst src))
    (def old (src n))
    (put src n 71)
    (if (< n 1) (put dst 1 60) (put dst 1 88))
    (put dst 0 (src 2))
    (put dst 2 old)
    (put src n old))
  sum)
(def src @[9 -2147483648 6])
(def dst @[0 0 0])
(print (process dst src (scan-number (get (dyn :args) 1))))
(print (string/format "%q %q" src dst))
""")
    bank = work / "bank.ben"
    bank.write_text(saved.read_text().replace("(src n)", "(dst n)").replace("(put src n 71)", "(put dst n 71)"))
    for fixture, source, mode in [(saved, "decoded", 1), (bank, "banks[active]", 2)]:
        image = compile_program(fixture.stem, fixture, bounds=True)
        code = (work / (fixture.stem + "-native/native.c")).read_text()
        assert f"temp_9 = {source}[index];" in code and code.count("value = temp_9;") == 2
        assert "s[8] = bender_wrap_integer(temp_9);" in code
        check_linked(fixture.stem, fixture.read_text().split("(def src ")[0], [f"-DREAD_VALUE={mode}"])
        for key in ("0", "1", "2"):
            oracle = run(CLI, "--no-jit", fixture, key, BENDER_NATIVE_EXECUTORS="0").stdout
            assert compare(image, [key], oracle) == (1, 3)
            assert compare(image, [key], oracle, BENDER_NATIVE_FORCE_DEOPT="1") == (0, 0)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("requires Python assertions")
    if platform.system() not in ("Darwin", "Linux") or platform.machine() not in ("aarch64", "arm64", "x86_64"):
        print("SKIP: requires ARM64 or x86-64 macOS/Linux")
    else:
        with tempfile.TemporaryDirectory(dir=BUILD,prefix="retain-i32-") as tmp:
            qualify(Path(tmp))
