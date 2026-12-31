"""AI-authored linked Stage 1 AOT tests. Requires a supported Clang host."""
import ast
import json
import os
import platform
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
COMPILER = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-aot-machine.ben"


def check(base):
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_WPO_AOT_MACHINE="1",
               BENDER_WPO_SITES="1", BENDER_JIT="off", BENDER_AUTO_PGO_MIN_CALLS="1",
               BENDER_TIMESLICE="0", XDG_CACHE_HOME=str(base / "cache"))
    exe = base / "app"
    report = base / "work.json"

    def run(*args, **options):
        p = subprocess.run(args, stdin=subprocess.DEVNULL, cwd=base, capture_output=True,
                           timeout=180, env={**env, **options})
        if p.returncode:
            raise RuntimeError((args, p.stdout, p.stderr))
        return p

    def build(*flags, source=SOURCE, **settings):
        p = run(COMPILER, "build", source, "--no-jit", "--no-incremental", *flags,
                "-o", exe, **settings)
        log = (p.stdout + p.stderr).decode()
        code = (base / "app-native/native.c").read_bytes()
        plans = dict(re.findall(r"^wpo-machine-frame \d+ (\S+) .* weighted=(\d+)$", log, re.M))
        return plans, code, log

    def oracle(n):
        return run(COMPILER, "--no-jit", SOURCE, str(n), BENDER_NO_PROFILE="1").stdout

    def profile(n, hits, **options):
        p = run(exe, "--work-profile", report, str(n), BENDER_NO_PROFILE="1", **options)
        assert p.stdout == oracle(n), (n, p.stdout)
        data = json.loads(report.with_suffix(".json.sites.json").read_text())
        assert data["dropped"] == data["truncated"] == 0
        expected = dict(zip(("accumulate", "exchange", "divide-down", "mutate"), hits))
        actual = {}
        for row in data["sites"]:
            counts = row["machine_hits"], row["machine_misses"]
            if any(counts):
                assert row["name"] in expected and row["pc"] == 0
                assert row["name"] not in actual
                actual[row["name"]] = counts
        assert actual == {k: v for k, v in expected.items() if any(v)}, (actual, expected)
        print(n, options, "machine hits/misses:", actual)

    none = [(0, 0)] * 4
    own = [(4, 1), (4, 0), (4, 4), (0, 0)]
    refused = [(0, 5), (0, 4), (0, 8), (0, 0)]
    for flags, settings in [(("--no-wpo", "--no-pgo"), {}),
                            (("--production", "--no-pgo"), {"BENDER_WPO_AOT_MACHINE": "0"})]:
        plans, code, _ = build(*flags, **settings)
        assert not plans and b"nx_machine_" not in code
        profile(83, none)
    plans, cold, _ = build("--production")
    assert plans == dict.fromkeys(("accumulate", "exchange", "divide-down"), "0"), plans
    assert run(exe, "500", BENDER_WPO_TRAIN_VM="1").stdout == oracle(500)
    plans, trained, log = build("--production")
    assert "WPO feedback accepted" in log, log
    assert int(plans["accumulate"]) > 0 and int(plans["exchange"]) > 0, plans
    assert b"__builtin_expect" in trained and trained != cold
    assert trained == build("--production", BENDER_WPO_NOTES="1")[1]
    profile(83, own)
    profile(0, own)
    profile(65536, own, BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
    profile(65537, [(0, 5), (0, 4), (4, 4), (0, 0)])
    profile(83, refused, BENDER_TIMESLICE="1")
    profile(83, refused, BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")
    assert cold == build("--production", "--no-pgo")[1]
    generated = base / "app-native"
    manifest = dict(line.split(" ", 1)[::-1] for line in
                    (generated / "native-executors.txt").read_text().splitlines())
    ident = int(manifest["divide-down"])
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))
    def linked_probe(source, name, *defines):
        probe = base / name
        run("clang", "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off",
            "-UNDEBUG", "-I", ROOT / "build", "-I", ROOT / "src/include",
            "-I", ROOT / "src/conf", "-iquote", ROOT / "src/core", "-I", generated,
            *defines, ROOT / "test" / source,
            ROOT / "build/libbender.a", *libs, "-o", probe)
        print(run(probe, BENDER_NO_PROFILE="1").stdout.decode().strip())

    for override in (0, 1):
        linked_probe("wpo-aot-machine-guards.c", f"probe-{override}",
                     f"-DCODE=nx_{ident}_code", f"-DBODY=nx_machine_{ident}", f"-DOVERRIDE={override}")
    print("Stage 1 AOT machine: matched VM feedback, byte identity and recovery passed")
    mixed = ROOT / "test/fixtures/wpo-aot-regions.ben"
    expected = run(COMPILER, "--no-jit", mixed, BENDER_NO_PROFILE="1").stdout
    for enabled in ("0", "1"):
        # Keep the older AArch64 loop strip from owning both spans.
        _, code, log = build("--production", "--no-pgo", source=mixed, BENDER_NATIVE_LOOP_STRIP="0",
                             BENDER_WPO_AOT_MACHINE="0", BENDER_WPO_AOT_REGIONS=enabled)
        assert (b"_span_" in code) == (enabled == "1"), log
        for force in ("0", "1", "2"):
            p = run(exe, "--work-profile", report, BENDER_NO_PROFILE="1",
                    BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1",
                    BENDER_TIMESLICE="1", BENDER_NATIVE_FORCE_DEOPT=force)
            assert p.stdout == expected, (force, p.stdout, expected)
            data = json.loads(report.with_suffix(".json.sites.json").read_text())
            assert data["dropped"] == data["truncated"] == 0
            counts = {r["pc"]: (r["span_hits"], r["span_misses"]) for r in data["sites"]
                      if r["name"] == "update" and (r["span_hits"] or r["span_misses"])}
            if enabled == "0":
                assert not counts
            elif force == "0":
                assert counts == {4: (32, 0), 8: (16, 16)}, counts
            else:
                assert counts == {4: (0, 32), 8: (0, 32)}, counts
            print("interior spans", enabled, "force", force, counts)
    manifest = dict(line.split(" ", 1)[::-1] for line in
                    (generated / "native-executors.txt").read_text().splitlines())
    linked_probe("wpo-aot-span-guards.c", "probe-span", f"-DCODE=nx_{int(manifest['update'])}_code")

    # Exercise the live closure and interrupt path independently of timing.
    # AI-authored by OpenAI GPT-6.3 Astra.
    source = ROOT / "bench/benchmarksgame/mandelbrot.ben"
    for enabled in ("0", "1"):
        plans, code, log = build("--production", "--no-pgo", source=source,
                                 BENDER_WPO_AOT_RECOVERY="1", BENDER_WPO_MACHINE_CAPTURES=enabled)
        assert (b"/* WPO machine capture guard */" in code) == (enabled == "1"), log
        assert ("mandel-iter" in plans) == (enabled == "1"), log
    ident = re.search(r"^wpo-machine-frame (\d+) mandel-iter ", log, re.M)[1]
    linked_probe("wpo-machine-captures.c", "probe-captures",
                 f"-DCODE=nx_{ident}_code", f"-DBODY=nx_machine_{ident}")
    if platform.machine().lower() in ("aarch64", "arm64") and platform.system() in ("Linux", "Darwin"):
        _, code, log = build("--production", "--no-pgo", source=source,
                             BENDER_WPO_AOT_RECOVERY="1", BENDER_WPO_MACHINE_CAPTURES="1",
                             BENDER_WPO_AOT_MACHINE_ARM64="1")
        assert f"wpo-machine-arm64 {ident} mandel-iter frame=" in log, log
        assert f"Lnx_arm64_{ident}_raw:\\n".encode() in code
        linked_probe("wpo-machine-captures.c", "probe-captures-arm64", "-DTEST_ARM64=1",
                     f"-DCODE=nx_{ident}_code", f"-DBODY=nx_machine_{ident}")
        # Use the public flag and the same output path in both directions.
        # The generated leaf is a linker input; the executor keeps
        # the original bytecode guard and recovery path. AI-authored by OpenAI GPT-6.2 Astra.
        assembly = generated / "native-arm64.S"
        obj = generated / "native-arm64.o"

        def text_section(path):
            section = "__text" if platform.system() == "Darwin" else ".text"
            dump = run("objdump", "-s", "-j", section, path).stdout.decode()
            rows = re.findall(r"^\s*[0-9a-fA-F]+ ((?:[0-9a-fA-F]{8} ?){1,4})", dump, re.M)
            assert rows, dump
            return bytes.fromhex("".join(rows))

        def reference_text(embedded):
            # The independent assembler is an oracle in this test only.
            bodies = []
            for block in re.findall(rb"^__asm__\(\n(.*?)^\);", embedded, re.M | re.S):
                text = "".join(ast.literal_eval(line.decode().strip()) for line in block.splitlines())
                if re.search(r"^Lnx_arm64_\d+_raw:", text, re.M):
                    bodies.append(text)
            assert len(bodies) == 1
            ref = base / "reference.o"
            subprocess.run(["clang", "-c", "-x", "assembler", "-o", ref, "-"], cwd=base,
                           input=bodies[0].encode(), check=True)
            return text_section(ref)

        expected_text = reference_text(code)
        for backend in ("direct", "c", "direct"):
            _, code, log = build("--backend", backend, "--no-pgo", source=source,
                                 BENDER_WPO_AOT_MACHINE="0", BENDER_WPO_AOT_MACHINE_ARM64="1")
            expected = run(COMPILER, "--no-jit", source, "36", BENDER_NO_PROFILE="1").stdout
            assert run(exe, "36").stdout == expected
            assert run(exe, "36", BENDER_TIMESLICE="1", BENDER_NATIVE_FORCE_DEOPT="1").stdout == expected
            assert not assembly.exists()
            if backend == "direct":
                assert "direct AOT: 1 ARM64 object bodies" in log, log
                assert b"Lnx_arm64_" not in code and text_section(obj) == expected_text
                assert f"extern double nx_arm64_{ident}_body(".encode() in code
                assert f"nx_arm64_{ident}_body" in run("nm", exe).stdout.decode()
            else:
                assert not obj.exists() and "direct AOT:" not in log and b"nx_arm64_" not in code
                assert f"nx_arm64_{ident}_body" not in run("nm", exe).stdout.decode()
        empty = base / "constant.ben"
        empty.write_text('(print 42)\n')
        _, code, log = build("--backend", "direct", "--no-pgo", source=empty)
        assert "direct AOT: 0 ARM64 object bodies" in log and b"Lnx_arm64_" not in code
        assert not assembly.exists() and not obj.exists() and run(exe).stdout == b"42\n"
        _, _, log = build("--backend", "direct", "--no-pgo")
        assert "direct AOT: 3 ARM64 object bodies" in log
        profile(83, own)
        profile(83, refused, BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")
        # Recheck interrupted slots after linear scan changes homes.
        # AI-authored by OpenAI GPT-6.3 Astra.
        for fast in ("0", "1"):
            _, wide, log = build("--production", "--no-pgo", source=source,
                                 BENDER_WPO_AOT_RECOVERY="1", BENDER_WPO_MACHINE_CAPTURES="1",
                                 BENDER_WPO_AOT_MACHINE_ARM64="1", BENDER_WPO_ARM64_ARG_REGS="1",
                                 BENDER_WPO_MACHINE_ARM64_FAST=fast, BENDER_WPO_MACHINE_NAN_CHAIN=fast)
            assert f"wpo-machine-arm64 {ident} mandel-iter frame=" in log, log
            leaf = wide.split(f"Lnx_arm64_{ident}_raw:\\n".encode(), 1)[1].split(b".cfi_endproc", 1)[0]
            assert re.search(rb"\bd2\b", leaf)
            linked_probe("wpo-machine-captures.c", "probe-wide-" + fast, "-DTEST_ARM64=1",
                         f"-DCODE=nx_{ident}_code", f"-DBODY=nx_machine_{ident}")
            expected_text = reference_text(wide)
            _, code, log = build("--backend", "direct", "--no-pgo", source=source,
                                 BENDER_WPO_ARM64_ARG_REGS="1", BENDER_WPO_MACHINE_ARM64_FAST=fast,
                                 BENDER_WPO_MACHINE_NAN_CHAIN=fast)
            assert "direct AOT: 1 ARM64 object bodies" in log, log
            assert b"Lnx_arm64_" not in code and text_section(obj) == expected_text

    partition_source = base / "capture-partition.ben"
    partition_source.write_text("""
(def runtime-bound (scan-number "7"))
(defn capture-refused [x]
  (var i 0)
  (var total x)
  (while (< i runtime-bound)
    (set total (+ total i))
    (++ i))
  total)
(print (capture-refused 3))
""" + source.read_text())
    # A strip calling a lexical helper independently requires the primary unit.
    # Disable that constraint to isolate capture admission. AI-authored by OpenAI GPT-6.3 Astra.
    _, code, log = build("--production", "--no-pgo", source=partition_source,
                         BENDER_NATIVE_LOOP_STRIP="0",
                         BENDER_WPO_DIRECT="0", BENDER_WPO_UNBOXED="0",
                         BENDER_AOT_PARTITIONS="2", BENDER_WPO_AOT_RECOVERY="1",
                         BENDER_WPO_MACHINE_CAPTURES="1", BENDER_WPO_NOTES="1")
    accepted = re.findall(r"^wpo-machine-frame (\d+) mandel-iter ", log, re.M)
    rejected = re.findall(r"^wpo-machine-refused (\d+) capture-refused machine-capture-literal$", log, re.M)
    assert len(accepted) == len(rejected) == 1, log
    accepted_id, rejected_id = accepted[0], rejected[0]
    rejected_entry = f"bender_aot_part_exec_{rejected_id}".encode()
    part = (generated / "native-part-1.c").read_bytes()
    assert f"static int nx_machine_{accepted_id}(".encode() in code
    assert b"/* WPO machine capture guard */" in code
    assert f"static BenderNativeStep nx_{accepted_id}(".encode() in code
    assert f"bender_aot_part_exec_{accepted_id}(".encode() not in part
    descriptor = f"static const BenderNativeCode nx_{rejected_id}_code = {{".encode()
    assert descriptor + rejected_entry + b"," in code
    assert b"BenderNativeStep " + rejected_entry + b"(" in part
    assert f"nx_machine_{rejected_id}(".encode() not in code + part
    expected = run(COMPILER, "--no-jit", partition_source, "24", BENDER_NO_PROFILE="1").stdout
    assert expected.startswith(b"24\nP4\n24 24\n") and len(expected) == 12 + 24 * 3
    assert run(exe, "24", BENDER_NO_PROFILE="1").stdout == expected


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        check(Path(folder))
