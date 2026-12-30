"""AI-authored offline checks of pair benchmark accounting and linked evidence."""
from collections import Counter
import os
from pathlib import Path
import platform
import subprocess
import tempfile
import unittest

from wpo_pair_count import (
    ARMS, BUILD, CC_OPTIONS, CHECKSUM, METAL, N, RET, ROOT, check_aot_compile,
    check_counts, compare_bodies, linked_bodies, orders, parse, record_compiler,
    resolve_compiler,
)


SITES = dict(zip(RET, ("11", "12", "13")))


class PairCountTests(unittest.TestCase):
    def test_schedule(self):
        rows = list(orders())
        self.assertEqual(len(rows), 12)
        for row in rows:
            self.assertCountEqual(row, ARMS)
        for pos in zip(*rows):
            self.assertEqual(Counter(pos), Counter({a: 2 for a in ARMS}))
        pairs = Counter(pair for row in rows for pair in zip(row, row[1:]))
        self.assertEqual(pairs, Counter({(a, b): 2 for a in ARMS for b in ARMS if a != b}))

    def test_results(self):
        self.assertEqual(parse(f"{CHECKSUM},1.25\n".encode()), 1.25)
        for result in ("0,1", f"{CHECKSUM},nan", f"{CHECKSUM},inf", f"{CHECKSUM},0"):
            with self.assertRaises(ValueError):
                parse(result.encode())

    def test_census(self):
        hits = 2 * N
        lines = [f"pair-count-census {name} {hits} 0 0 0 {hits * pc} " + f"{hits} " * pc + "0"
                 for name, (pc, _) in RET.items()]
        log = "\n".join(lines)
        self.assertEqual(set(check_counts(log.encode())), set(RET))
        for bad in (lines[0], log + "\n" + lines[0], log[:-1] + "1", log.replace(" 0 ", " 1 ", 1),
                    log.replace(" 0 0 0 ", " 0 1 0 ", 1), log.replace(" 0 0 0 ", " 0 0 1 ", 1),
                    log.replace("pair-sum", "unknown"), log.replace(str(hits), "0", 1),
                    log.replace(str(3 * hits), "3", 1)):
            with self.assertRaises(ValueError):
                check_counts(bad.encode())

    def test_joined_census_requires_both_arms(self):
        lines = []
        for name, tail in zip(RET, (1, 3, 4)):
            pcs = [2*N] + [N]*7 + [2*N]*tail + [0]
            lines.append(f"pair-count-census {name} {2*N} 0 0 0 {sum(pcs)} " + " ".join(map(str, pcs)))
        log = "\n".join(lines).encode()
        counts = check_counts(log, joined=True)
        self.assertEqual(sum(c["ops"] for c in counts.values()), 4_300_000)
        with self.assertRaises(ValueError):
            check_counts(log)
        # Same total retired operations, different branch PCs.
        with self.assertRaises(ValueError):
            check_counts(log.replace(b"100000 100000", b"200000 0", 1), joined=True)

    def test_telemetry(self):
        timed = "NX_TICK(); NX_RETIRE(2);"
        probe = "bender_native_work_event(d,0,BENDER_WORK_MACHINE_HIT); " + timed
        compare_bodies(timed, probe)
        for a, b in ((timed, timed), (probe, probe), (timed, probe.replace("2", "1"))):
            with self.assertRaises(ValueError):
                compare_bodies(a, b)

    def test_aot_compile_conditions(self):
        cc = "/toolchain/clang"
        exe = Path("/capture dir/count")
        includes = ["-I", str(BUILD), "-I", str(ROOT / "src/include")]
        generated = exe.parent / "count-native"
        prefix = [cc, "--no-default-config"]
        probe = [*prefix, "-E", "-P", *includes, str(generated / "native-capability-probe.c")]
        argv = [*prefix, "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math",
                "-ffp-contract=off", "-w", "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
                "-DBENDER_NATIVE_TELEMETRY=0", '-DBENDER_AOT_SRC_HASH="123"',
                '-DBENDER_AOT_PATH_TAG="456"', *includes, str(exe.with_suffix(".c")),
                str(generated / "native.c"), str(BUILD / "libbender.a"), *METAL,
                "-lm", "-lpthread", "-o", str(exe)]

        def trace(*invocations):
            return "".join("\0".join(args) + "\0\0" for args in invocations).encode()

        self.assertEqual(check_aot_compile(trace(probe, argv), cc, exe, telemetry=False), argv)
        instrumented = [a for a in argv if a != "-DBENDER_NATIVE_TELEMETRY=0"]
        self.assertEqual(check_aot_compile(trace(probe, instrumented), cc, exe, telemetry=True), instrumented)
        changed = [
            trace(argv),
            trace(probe, argv, argv),
            trace(["/usr/bin/cc", *probe[1:]], argv),
            trace(probe, ["/usr/bin/cc", *argv[1:]]),
            trace(probe, instrumented),
            trace(probe, [*argv[:-2], "-fprofile-use", *argv[-2:]]),
            trace(probe, [a.replace("-O3", "-O2") for a in argv]),
            trace(probe, [a.replace("-ffp-contract=off", "-ffp-contract=fast") for a in argv]),
            trace(probe, [a.replace("native.c", "other.c") for a in argv]),
            trace(probe, [*argv[:-1], "/capture dir/other"]),
        ]
        for record in changed:
            with self.subTest(record=record), self.assertRaises(ValueError):
                check_aot_compile(record, cc, exe, telemetry=False)

    def test_linked_disassembly_tampering(self):
        heading = "count:\tfile format mach-o arm64\n\nDisassembly of section __TEXT,__text:\n\n"
        main = "0000000100000328 <_main>:\n100000328:  ret\n"
        blocks = [f"{addr:016x} <_nx_pair_count_{ident}>:\n{addr:x}:  mov w0, #0x1\n{addr + 4:x}:  ret\n"
                  for ident, addr in zip(SITES.values(), (0x10000032c, 0x100000334, 0x10000033c))]
        assembly = heading + main + "".join(blocks)
        checked = linked_bodies(assembly, SITES)
        joins = assembly.replace("_nx_pair_count_", "_nx_join_")
        self.assertEqual(set(linked_bodies(joins, SITES, joined=True)), set(SITES))
        for joined, wrong in ((False, joins), (True, assembly), (True, joins + blocks[0])):
            with self.assertRaises(ValueError):
                linked_bodies(wrong, SITES, joined)
        self.assertEqual({name: data["instructions"] for name, data in checked.items()},
                         dict.fromkeys(SITES, 2))
        self.assertEqual(linked_bodies(heading + main, {}), {})
        for tampered in (
            assembly.replace("arm64", "x86-64"), assembly.replace(main, ""),
            assembly.replace(blocks[1], ""), assembly.replace(blocks[1], "100000334: bl _nx_pair_count_12\n"),
            assembly.replace("100000338:  ret", "10000033a:  ret"), assembly + blocks[0],
            assembly.replace("100000334:  mov w0, #0x1\n100000338:  ret\n", ""),
            assembly.replace("_nx_pair_count_13", "_nx_pair_count_99"),
        ):
            with self.subTest(tampered=tampered), self.assertRaises(ValueError):
                linked_bodies(tampered, SITES)
        with self.assertRaises(ValueError):
            linked_bodies(assembly, {})
        with self.assertRaises(ValueError):
            linked_bodies("", {})

    @unittest.skipUnless(platform.system() == "Darwin" and platform.machine() == "arm64",
                         "requires macOS arm64 Clang and objdump")
    def test_linked_executables(self):
        cc = resolve_compiler("/usr/bin/clang")
        # The checked binary is never launched. Distinct noinline functions
        # give objdump real linked text symbols with different bodies.
        bodies = "".join(f"__attribute__((noinline)) static int nx_pair_count_{i}(int x)"
                         f" {{ return x + {i}; }}\n" for i in SITES.values())
        calls = " + ".join(f"nx_pair_count_{i}(x)" for i in SITES.values())
        with tempfile.TemporaryDirectory(prefix="pair-count-offline-") as directory:
            out = Path(directory)
            wrapper = out / "record cc"
            record_compiler(wrapper, cc)
            for name, source in (("count", bodies + f"int main(int x) {{ return {calls}; }}\n"),
                                 ("wpo", "int main(void) { return 0; }\n")):
                unit = out / f"{name}.c"
                unit.write_text(source)
                exe = out / name
                trace = out / f"{name}.compiler-argv"
                args = ["-O3", str(unit), "-o", str(exe)]
                subprocess.run([wrapper, *args], env={**os.environ, "PAIR_COUNT_CC_TRACE": str(trace)},
                               check=True, capture_output=True)
                self.assertEqual(trace.read_bytes(), "\0".join([cc, *CC_OPTIONS, *args, "", ""]).encode())
                asm = subprocess.check_output(["/usr/bin/objdump", "-d", "--disassemble-zeroes",
                                               "--no-show-raw-insn", "--section=__text", exe], text=True)
                self.assertEqual(linked_bodies(asm, SITES if name == "count" else {}).keys(),
                                 SITES.keys() if name == "count" else set())
                with self.assertRaises(ValueError):
                    linked_bodies(asm, {} if name == "count" else SITES)


if __name__ == "__main__":
    unittest.main()
