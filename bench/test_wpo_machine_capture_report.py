"""AI-authored, deterministic fixtures for offline machine-capture verification."""

import csv
from copy import deepcopy
import json
from pathlib import Path
from statistics import median
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile

from wpo_machine_captures import (
    ARMS, ARM64_BASE, ARM64_EDGE_ARMS, ARM64_EDGE_OFF, ARM64_EDGE_ON, ARM64_FAST,
    ARM64_REGISTER_ARMS, ARM64_REGISTERS, FIXTURE, FORCED, HOT, ROOT, RUNTIME, SIZES,
    artifact, build_flags, capture_orders, linked_arm64, linked_capture_arm64, panel_settings, selection,
)
from wpo_machine_capture_report import (
    ARM64_EDGE_CSV_HEADER, ARM64_REGISTER_CSV_HEADER, CSV_HEADER, SOURCE_NAMES, verify,
)


ORIGINAL = Path("/recorded/tree")
OUT = Path("/recorded/capture")
CLANG = "/usr/bin/clang"
REVISION = "123456789" + "a" * 31
DISASSEMBLY = """\
0000000000000100 <_nx_42>:
     100: bl 0x200
0000000000000200 <_nx_machine_42>:
     200: bl 0x300
0000000000000300 <physical>:
     300: ldp x1, x2, [x0, #8]
     304: ldr x3, [x0, #24]
     308: mov w4, wzr
     30c: ret
"""


def physical_assembly(arm, *, edge_snapshot=False):
    label = "Lnx_arm64_42_raw"
    miss = f"{label}_miss"
    exit_label = f"{label}_exit"
    frame = 16 if arm == ARM64_BASE or edge_snapshot else 0
    lines = [f"{label}:", ".cfi_startproc"]
    if frame:
        lines += ["\tmovz x17, #16", "\tsub sp, sp, x17", ".cfi_def_cfa_offset 16",
                  "\tstr d0, [sp, #0]"]
    lines += ["\tldp x1, x2, [x0, #8]", "\tldr x3, [x0, #24]", "\tmov w4, wzr",
              "\tldr w16, [x1]", f"\tcbnz w16, {miss}"]
    if frame:
        lines.append("\tldp d0, d1, [sp, #0]")
    check_nan = ["\tfmov x16, d0", "\tand x17, x16, #0x7fffffffffffffff",
                 "\tmovz x8, #0x7ff0, lsl #48", "\tcmp x17, x8", "\tb.ls 1f", f"\tb {miss}", "\t1:"]
    if arm == ARM64_FAST:
        lines += ["\tfadd d0, d0, d1", "\tfmul d0, d0, d1",
                  "\tfcmp d1, #0.0", "\tb.ne 1f", f"\tb {miss}", "\t1:", "\tfdiv d0, d0, d1",
                  "\tfcmp d0, d0", f"\tb.vs {miss}"]
    else:
        lines += ["\tfadd d0, d0, d1", *check_nan, "\tfmul d0, d0, d1", *check_nan,
                  "\tfmov x16, d1", "\tlsl x16, x16, #1", "\tcbnz x16, 1f", f"\tb {miss}", "\t1:",
                  "\tfdiv d0, d0, d1", *check_nan]
    lines += [f"\tb {exit_label}", f"{miss}:", "\tfmov d0, xzr", f"{exit_label}:"]
    if frame:
        lines += ["\tmovz x17, #16", "\tadd sp, sp, x17", ".cfi_def_cfa_offset 0"]
    lines += ["\tret", ".cfi_endproc"]
    quoted = "".join("    " + json.dumps(line + "\n") + "\n" for line in lines)
    return frame, f"__asm__(\n{quoted});\n"


def register_disassembly(arm, *, edge_snapshot=False, start=0x300):
    # Match objdump's movz aliases, local branch addresses, and omitted zero offsets.
    frame = arm == ARM64_BASE or edge_snapshot
    lines = ["mov x17, #0x10 ; =16", "sub sp, sp, x17", "str d0, [sp]"] if frame else []
    lines += ["ldp x1, x2, [x0, #0x8]", "ldr x3, [x0, #0x18]", "mov w4, wzr",
              "ldr w16, [x1]", "cbnz w16, @miss"]
    if frame:
        lines.append("ldp d0, d1, [sp]")
    infinity = ("mov x8, #0x7ff0000000000000 ; =9218868437227405312" if frame
                else "movz x8, #0x7ff0, lsl #48")
    slow_nan = ["fmov x16, d0", "and x17, x16, #0x7fffffffffffffff", infinity,
                "cmp x17, x8", "b.ls @skip", "b @miss"]
    if arm == ARM64_FAST:
        lines += ["fadd d0, d0, d1", "fmul d0, d0, d1",
                  "fcmp d1, #0.0", "b.ne @skip", "b @miss", "fdiv d0, d0, d1",
                  "fcmp d0, d0", "b.vs @miss"]
    else:
        lines += ["fadd d0, d0, d1", *slow_nan, "fmul d0, d0, d1", *slow_nan,
                  "fmov x16, d1", "lsl x16, x16, #1", "cbnz x16, @skip", "b @miss",
                  "fdiv d0, d0, d1", *slow_nan]
    lines.append("b @exit")
    miss = start + 4 * len(lines)
    lines.append("fmov d0, xzr")
    if frame:
        lines += ["mov x17, #0x10 ; =16", "add sp, sp, x17"]
    lines.append("ret")

    output = DISASSEMBLY.split("     300:", 1)[0]
    output = output.replace("bl 0x300", f"bl {start:#x}").replace(f"{0x300:016x}", f"{start:016x}")
    for index, ins in enumerate(lines):
        address = start + 4 * index
        for marker, dest in (("@miss", miss), ("@exit", miss + 4), ("@skip", address + 8)):
            ins = ins.replace(marker, f"{dest:#x} <physical+{dest - start:#x}>")
        opcode, _, operands = ins.partition(" ")
        output += f"     {address:x}:      \t{opcode}\t{operands}\n"
    return output


def fixture(directory, oracles, *, arm64_registers=False, verify_only=False, edge_status=None):
    arm64_edges = edge_status is not None
    aot_arms, arms, contrasts, runtime = panel_settings(arm64_registers, arm64_edges=arm64_edges)
    if edge_status == "inactive":
        contrasts = ()

    def write(name, data):
        path = directory / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data if isinstance(data, bytes) else data.encode())
        return {**artifact(path), "file": name}

    report = dict(
        schema=1, status="complete", authorship="AI-authored test fixture", scope="test", metric="ms",
        revision=REVISION, platform="test host", logical_cpus=2,
        compiler={**write("bender", b"synthetic compiler"), "version": f"Bender-{REVISION[:9]}"},
        cc=dict(version="test Clang", target="arm64-apple-darwin"), verify_only=verify_only,
        env=dict(CC=CLANG, LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
                 BENDER_NUM_THREADS="1", BENDER_LANES="0", BENDER_TIMESLICE="0",
                 BENDER_TOOLS=str(ORIGINAL / "tools"), XDG_CACHE_HOME=str(OUT / "cache")),
        forced_env=FORCED, arms=arms, runtime=deepcopy(runtime),
        sources={str(name): artifact(ROOT / name) for name in SOURCE_NAMES}, builds={}, inputs={},
    )
    if arm64_edges:
        report["arm64_edges"] = dict(host_arch="arm64", status=edge_status)
    for label in (*arms, *(f"probe-{arm}" for arm in aot_arms)):
        arm = label.removeprefix("probe-")
        probe = label != arm
        log = ""
        build = report["builds"][label] = dict(binary=write(label, f"synthetic {label}"), env={})
        image = str(OUT / label)
        if arm == "c":
            build["argv"] = [CLANG, "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off",
                             str(ORIGINAL / SOURCE_NAMES[1]), "-o", image]
        else:
            build["argv"] = [str(ORIGINAL / "build/bender"), "build", str(ORIGINAL / SOURCE_NAMES[0]),
                             "--production", "--no-pgo", "--no-jit", "--no-incremental", "-o", image]
            build["env"] = build_flags(arm, aot_arms[arm], probe)
            native = "static const uint32_t nx_42_words[] = {12,13};\n"
            if probe:
                native += "bender_native_work_event(fn->def, 0, BENDER_WORK_MACHINE_HIT);\n"
            if aot_arms[arm][2]:
                native += "static int nx_machine_42(void) {\n  /* WPO machine capture guard */\n}\n"
                log += "wpo-machine-frame 42 mandel-iter return=1 polls=1 weighted=0\n"
                log += "wpo-machine-recovery 42 mandel-iter slots=1\n"
            build["linked_arm64"] = None
            if aot_arms[arm][3]:
                if arm64_registers or arm64_edges:
                    physical_arm = ARM64_FAST if arm64_edges else arm
                    snapshot = edge_status == "active" and arm == ARM64_EDGE_OFF
                    frame, generated = physical_assembly(physical_arm, edge_snapshot=snapshot)
                    native += generated
                    disassembly = register_disassembly(physical_arm, edge_snapshot=snapshot,
                                                       start=0x400 if arm64_edges and probe else 0x300)
                else:
                    frame = 0
                    native += r'"Lnx_arm64_42_raw:\n"' + "\n"
                    disassembly = DISASSEMBLY
                log += f"wpo-machine-arm64 42 mandel-iter frame={frame}\n"
                build["disassembly"] = write(f"{label}.disassembly", disassembly)
                build["linked_arm64"] = linked_arm64(disassembly, {HOT: "42"})
            build["native_c"] = write(f"{label}-native/native.c", native)
            write(f"{label}-native/native-executors.txt", "42 mandel-iter\n")
            build["plan"] = selection(directory / f"{label}-native", log, arm,
                                       arm64_registers=arm64_registers)
            if arm64_edges:
                build["linked_arm64"] = linked_capture_arm64(disassembly, build["plan"], label)
        build["log"] = write(f"{label}.log", log or "\n")

    for size, pbm in oracles.items():
        oracle = write(f"oracle-{size}.pbm", pbm)
        digest = oracle["sha256"]
        entry = report["inputs"][str(size)] = dict(
            oracle=oracle, checks=dict.fromkeys(arms, digest), probes={}, blocks=[])
        if arm64_edges:
            entry["stdout"] = {arm: write(f"{arm}-{size}.pbm", pbm) for arm in arms}
        for arm in aot_arms:
            samples = entry["probes"][arm] = {}
            capture = aot_arms[arm][2]
            modes = ("normal", "forced", "helper-enabled") if capture else ("normal", "forced")
            for mode in modes:
                hits = size * size if capture and mode == "normal" else 0
                misses = size * size if arm64_edges and mode == "forced" else 0
                label = f"probe-{arm}-{size}-{mode}.json"
                row = dict(name="mandel-iter", source=str(ORIGINAL / SOURCE_NAMES[0]),
                           pc=0, word=12, words=2, machine_hits=hits, machine_misses=misses)
                profile = dict(schema=1, deterministic={"native_entries": 1}, advisory_gc={},
                               top_native_ops=[], top_vm_exits=[])
                flags = {} if mode == "helper-enabled" else runtime[arm]
                if mode == "forced":
                    flags = {**flags, **FORCED}
                samples[mode] = dict(
                    work_profile=write(label, json.dumps(profile)),
                    sites=write(label + ".sites.json", json.dumps(
                        dict(schema=1, dropped=0, truncated=0, sites=[row]))),
                    entry_sites=[row] if hits or misses else [],
                    mandel_iter_machine_hits=hits, all_machine_hits=hits,
                    runtime=flags, stdout_sha256=digest,
                )
                if arm64_edges:
                    samples[mode]["stdout"] = write(f"{label.removesuffix('.json')}.pbm", pbm)
        if verify_only:
            continue
        for index, order in enumerate(capture_orders(arms), 1):
            ms = {arm: float(index + position) for position, arm in enumerate(order)}
            entry["blocks"].append(dict(order=order, ms=ms, load_before=[0, 1, 2], load_after=[1, 2, 3],
                                          paired_ratios={f"{a}/{b}": ms[a] / ms[b] for a, b in contrasts}))
            if arm64_edges:
                entry["blocks"][-1]["stdout"] = {arm: write(f"timed-{size}-{index}-{arm}.pbm", pbm) for arm in arms}
        entry["median_ms"] = {arm: median(block["ms"][arm] for block in entry["blocks"]) for arm in arms}
        entry["median_paired_ratios"] = {
            key: median(block["paired_ratios"][key] for block in entry["blocks"])
            for key in entry["blocks"][0]["paired_ratios"]
        }
    return report


class CaptureReportTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory(prefix="wpo-machine-report-test-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.capture = self.root / "capture"
        self.csv = self.root / "samples.csv"
        self.oracles = {200: FIXTURE.read_bytes(), 1600: b"P4\n1600 1600\n" + bytes(1600 * 200)}
        reference = patch("wpo_machine_capture_report.pbm_reference", side_effect=self.oracles.__getitem__)
        reference.start()
        self.addCleanup(reference.stop)
        self.report = fixture(self.capture, self.oracles)
        self.save()

    def save(self):
        (self.capture / "results.json").write_text(json.dumps(self.report), encoding="utf-8")

    def register_capture(self, *, verify_only=False):
        self.capture = self.root / "register-capture"
        self.report = fixture(self.capture, self.oracles, arm64_registers=True, verify_only=verify_only)
        self.save()

    def edge_capture(self, status="active", *, verify_only=False):
        self.capture = self.root / "edge-capture"
        self.report = fixture(self.capture, self.oracles, edge_status=status, verify_only=verify_only)
        self.save()

    def test_directory_and_archives_export_identical_samples(self):
        rows = verify(self.capture, self.csv, compiler_path=self.capture / "bender", revision=REVISION)
        self.assertEqual(len(rows), len(SIZES) * 10 * len(ARMS))
        with self.csv.open(newline="", encoding="utf-8") as stream:
            reader = csv.DictReader(stream)
            self.assertEqual(reader.fieldnames, list(CSV_HEADER))
            self.assertNotIn("frame_bytes", reader.fieldnames)
            samples = list(reader)
        physical = next(row for row in samples if row["arm"] == "captures-arm64")
        self.assertEqual((physical["s1a"], physical["arm64_linked"], physical["normal_machine_hits"],
                          physical["forced_machine_hits"], physical["helper_enabled_machine_hits"]),
                         ("0", "True", "40000", "0", "0"))
        ordinary = next(row for row in samples if row["arm"] == "wpo")
        self.assertEqual((ordinary["s1a"], ordinary["helper_enabled_machine_hits"]), ("default", ""))
        with self.assertRaises(FileExistsError):
            verify(self.capture, self.csv)
        zipped = self.root / "capture.zip"
        with ZipFile(zipped, "w") as archive:
            for path in self.capture.rglob("*"):
                if path.is_file():
                    archive.write(path, path.relative_to(self.root))
        tarred = self.root / "capture.tgz"
        with tarfile.open(tarred, "w:gz") as archive:
            archive.add(self.capture, arcname=".")
        self.assertEqual(verify(zipped), rows)
        self.assertEqual(verify(tarred), rows)

    def test_rejects_inconsistent_receipts_before_export(self):
        def reject(record, key, value, message):
            original = record[key]
            record[key] = value
            self.save()
            with self.assertRaisesRegex(ValueError, message):
                verify(self.capture, self.csv)
            self.assertFalse(self.csv.exists())
            record[key] = original

        entry = self.report["inputs"]["1600"]
        block = entry["blocks"][0]
        reject(self.report, "status", "measuring", "complete capture")
        reject(self.report["runtime"], "wpo", RUNTIME["captures"], "S1A")
        reject(self.report["sources"][str(SOURCE_NAMES[0])], "sha256", "0" * 64, "SHA-256")
        reject(self.report["builds"]["captures"], "argv", [], "wrong build")
        reject(entry["checks"], "c", "0" * 64, "PBM hashes")
        reject(entry["probes"]["captures"]["helper-enabled"], "runtime", RUNTIME["captures"], "runtime")
        reject(entry["probes"]["captures"]["normal"], "mandel_iter_machine_hits", 0, "probe summary")
        reject(block, "order", block["order"][::-1], "balanced arm order")
        reject(block["ms"], "wpo", float("nan"), "invalid elapsed")
        reject(block["paired_ratios"], "captures/c", 9, "paired ratios")
        reject(entry["median_ms"], "captures", 99, "medians")

    def test_rechecks_linked_physical_calls_after_digest_validation(self):
        path = self.capture / "captures-arm64.disassembly"
        path.write_text(DISASSEMBLY.replace("mov w4, wzr", "mov w5, wzr"), encoding="utf-8")
        self.report["builds"]["captures-arm64"]["disassembly"] = artifact(path)
        self.save()
        with self.assertRaisesRegex(RuntimeError, "expected one linked physical call"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())

    def test_rechecks_forced_site_counters_after_digest_validation(self):
        sample = self.report["inputs"]["200"]["probes"]["captures"]["forced"]
        path = self.capture / sample["sites"]["file"]
        sites = json.loads(path.read_bytes())
        sites["sites"].append(dict(name="unrelated", machine_hits=1, machine_misses=0))
        path.write_text(json.dumps(sites), encoding="utf-8")
        sample["sites"] = artifact(path)
        self.save()
        with self.assertRaisesRegex(ValueError, "forced deopt recorded machine hits"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())

    def test_rechecks_oracle_pbm_after_digest_validation(self):
        path = self.capture / "oracle-1600.pbm"
        path.write_bytes(self.oracles[1600][:-1] + b"\x80")
        self.report["inputs"]["1600"]["oracle"] = artifact(path)
        self.save()
        with self.assertRaisesRegex(ValueError, "PBM mismatch"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())

    def test_arm64_registers_exports_all_five_arms_and_physical_metrics(self):
        self.register_capture()
        expected_arms = ("wpo", ARM64_BASE, ARM64_REGISTERS, ARM64_FAST, "c")
        self.assertEqual(self.report["arms"], expected_arms)
        switches = ("BENDER_WPO_ARM64_ARG_REGS", "BENDER_WPO_MACHINE_ARM64_FAST",
                    "BENDER_WPO_MACHINE_NAN_CHAIN")
        for arm, expected in zip(ARM64_REGISTER_ARMS, ((), switches[:1], switches)):
            for label in (arm, f"probe-{arm}"):
                flags = self.report["builds"][label]["env"]
                self.assertEqual({key: flags[key] for key in switches if key in flags},
                                 dict.fromkeys(expected, "1"))
        rows = verify(self.capture, self.csv, arm64_registers=True)
        with self.csv.open(newline="", encoding="utf-8") as stream:
            reader = csv.DictReader(stream)
            self.assertEqual(reader.fieldnames, list(ARM64_REGISTER_CSV_HEADER))
            samples = {row["arm"]: row for row in reader if row["n"] == "200"}
        self.assertEqual(set(samples), set(expected_arms))
        self.assertEqual(len(rows), len(SIZES) * 10 * len(expected_arms))
        keys = ("frame_bytes", "stack_loads", "stack_stores", "arithmetic_guards")
        expected_metrics = (("16", "1", "1", "4"), ("0", "0", "0", "4"), ("0", "0", "0", "2"))
        for arm, expected in zip(ARM64_REGISTER_ARMS, expected_metrics):
            row = samples[arm]
            self.assertEqual(tuple(row[key] for key in keys), expected)
            self.assertEqual((row["s1a"], row["arm64_linked"], row["normal_machine_hits"],
                              row["forced_machine_hits"], row["helper_enabled_machine_hits"]),
                             ("0", "True", "40000", "0", "0"))
            self.assertGreater(float(row[f"median_paired_ratio_{arm}/c"]), 0)
        for arm in ("wpo", "c"):
            self.assertTrue(all(samples[arm][key] == "" for key in keys))
        zipped = self.root / "register-capture.zip"
        with ZipFile(zipped, "w") as archive:
            for path in self.capture.rglob("*"):
                if path.is_file():
                    archive.write(path, path.relative_to(self.root))
        self.assertEqual(verify(zipped), rows)

    def test_arm64_registers_qualifies_untimed_captures_and_requires_requested_panel(self):
        with self.assertRaisesRegex(ValueError, "expected an ARM64 registers panel"):
            verify(self.capture, arm64_registers=True)
        self.register_capture(verify_only=True)
        self.assertEqual(verify(self.capture, arm64_registers=True, verify_only=True), [])

    def test_arm64_registers_rechecks_every_linked_physical_build(self):
        self.register_capture()
        for arm in ARM64_REGISTER_ARMS:
            for label in (arm, f"probe-{arm}"):
                with self.subTest(label=label):
                    path = self.capture / f"{label}.disassembly"
                    build = self.report["builds"][label]
                    disassembly = path.read_text(encoding="utf-8")
                    path.write_text(disassembly.replace("mov\tw4, wzr", "mov\tw5, wzr"), encoding="utf-8")
                    build["disassembly"] = artifact(path)
                    self.save()
                    with self.assertRaisesRegex(RuntimeError, "expected one linked physical call"):
                        verify(self.capture, self.csv)
                    path.write_text(disassembly, encoding="utf-8")
                    build["disassembly"] = artifact(path)
        self.assertFalse(self.csv.exists())

    def test_arm64_registers_rechecks_linked_metrics_after_digest_validation(self):
        self.register_capture()
        for label, original, replacement, message in (
            (ARM64_BASE, "mov\tx17, #0x10", "mov\tx17, #0x20", "frame does not match"),
            (f"probe-{ARM64_BASE}", "add\tsp, sp, x17", "add\tsp, sp, x16", "frame does not match"),
            (ARM64_BASE, "str\td0, [sp]", "str\td0, [sp, #-0x10]!", "frame does not match"),
            (ARM64_BASE, "str\td0, [sp]", "str\td0, [x5]", "stack_stores=0"),
            (f"probe-{ARM64_BASE}", "ldp\td0, d1, [sp]", "ldp\td0, d1, [x5]", "stack_loads=0"),
            (ARM64_REGISTERS, "ldr\tw16, [x1]", "ldr\tw16, [sp]", "stack_loads=1"),
            (ARM64_REGISTERS, "b.ls\t", "b.hi\t", "arithmetic_guards=3"),
            (f"probe-{ARM64_REGISTERS}", "lsl\tx16, x16, #1", "lsl\tx16, x16, #2", "arithmetic_guards=3"),
            (ARM64_FAST, "b.vs\t", "b.vc\t", "arithmetic_guards=1"),
            (ARM64_FAST, "b.vs\t0x", "b.vs\t0x300 <physical> ; was 0x", "arithmetic_guards=1"),
            (f"probe-{ARM64_FAST}", "fcmp\td1, #0.0", "fcmp\td2, #0.0", "arithmetic_guards=1"),
            (f"probe-{ARM64_FAST}", "ret\t", "nop\t", "no contiguous return"),
        ):
            with self.subTest(label=label, original=original):
                path = self.capture / f"{label}.disassembly"
                build = self.report["builds"][label]
                disassembly = path.read_text(encoding="utf-8")
                bad = disassembly.replace(original, replacement, 1)
                self.assertNotEqual(disassembly, bad)
                proof = build["linked_arm64"]
                path.write_text(bad, encoding="utf-8")
                build["disassembly"] = artifact(path)
                build["linked_arm64"] = linked_arm64(bad, {"mandel-iter": "42"})
                self.save()
                with self.assertRaisesRegex(RuntimeError, message):
                    verify(self.capture, self.csv, arm64_registers=True)
                path.write_text(disassembly, encoding="utf-8")
                build["disassembly"] = artifact(path)
                build["linked_arm64"] = proof
        self.assertFalse(self.csv.exists())

    def test_arm64_registers_rejects_portable_fallback(self):
        self.register_capture()
        build = self.report["builds"][ARM64_REGISTERS]
        native = self.capture / build["native_c"]["file"]
        native.write_text(native.read_text().split("__asm__(\n")[0])
        build["native_c"] = {**artifact(native), "file": str(native.relative_to(self.capture))}
        log = self.capture / build["log"]["file"]
        log.write_text(log.read_text().split("wpo-machine-arm64 ")[0])
        build["log"] = artifact(log)
        self.save()
        with self.assertRaisesRegex(RuntimeError, "expected 1 generated ARM64 leaf"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())

    def test_arm64_registers_rejects_invalid_selection_runtime_and_probe_receipts(self):
        self.register_capture()
        entry = self.report["inputs"]["200"]
        samples = entry["probes"][ARM64_FAST]
        build = self.report["builds"][f"probe-{ARM64_FAST}"]
        for record, key, replacement, message in (
            (self.report["cc"], "target", "x86_64-apple-darwin", "requires an AArch64 Clang target"),
            (build["env"], "BENDER_WPO_MACHINE_NAN_CHAIN", "0", "wrong build"),
            (build["plan"]["arm64_leaf"], "arithmetic_guards", 0, "machine selection mismatch"),
            (entry["checks"], ARM64_REGISTERS, "0" * 64, "arm PBM hashes"),
            (samples["normal"], "runtime", {}, "incorrect runtime"),
            (samples["normal"], "mandel_iter_machine_hits", 0, "probe summary"),
            (samples["helper-enabled"], "stdout_sha256", "0" * 64, "incorrect runtime or PBM hash"),
        ):
            with self.subTest(key=key):
                original = record[key]
                record[key] = replacement
                self.save()
                with self.assertRaisesRegex(ValueError, message):
                    verify(self.capture, self.csv)
                record[key] = original
        self.assertFalse(self.csv.exists())

    def test_arm64_edges_holds_flags_matches_probes_and_exports_paired_samples(self):
        self.edge_capture()
        flags = [self.report["builds"][arm]["env"].copy() for arm in ARM64_EDGE_ARMS]
        self.assertEqual([env.pop("BENDER_WPO_ARM64_EDGE_MOVES") for env in flags], ["0", "1"])
        self.assertEqual(flags[0], flags[1])
        for key in ("ARM64_ARG_REGS", "MACHINE_ARM64_FAST", "MACHINE_NAN_CHAIN"):
            self.assertEqual(flags[0][f"BENDER_WPO_{key}"], "1")
        entry = self.report["inputs"]["200"]
        self.assertEqual([block["order"] for block in entry["blocks"]],
                         [list(ARM64_EDGE_ARMS), list(reversed(ARM64_EDGE_ARMS))] * 5)
        rows = verify(self.capture, self.csv, arm64_edges=True)
        self.assertEqual(len(rows), 40)
        with self.csv.open(newline="", encoding="utf-8") as stream:
            reader = csv.DictReader(stream)
            self.assertEqual(reader.fieldnames, list(ARM64_EDGE_CSV_HEADER))
            first, second = next(reader), next(reader)
        self.assertEqual([row["frame_bytes"] for row in (first, second)], ["16", "0"])
        self.assertEqual([row["stack_loads"] for row in (first, second)], ["1", "0"])
        self.assertEqual([row["stack_stores"] for row in (first, second)], ["1", "0"])
        self.assertEqual(second["edge_status"], "active")
        self.assertEqual(second["normal_machine_hits"], "40000")
        self.assertEqual(second["forced_machine_hits"], "0")
        self.assertEqual(second["forced_machine_misses"], "40000")
        self.assertEqual(second["helper_enabled_machine_hits"], "0")
        self.assertEqual(second[f"paired_ratio_{ARM64_EDGE_ON}/{ARM64_EDGE_OFF}"], "2.0")
        self.assertNotEqual(first["linked_leaf_sha256"], second["linked_leaf_sha256"])
        zipped = self.root / "edges.zip"
        with ZipFile(zipped, "w") as archive:
            for path in self.capture.rglob("*"):
                if path.is_file():
                    archive.write(path, path.relative_to(self.root))
        self.assertEqual(verify(zipped), rows)

    def test_arm64_edges_exports_unchanged_leaf_without_ratios(self):
        self.edge_capture("inactive")
        verify(self.capture, self.csv, arm64_edges=True)
        with self.csv.open(newline="", encoding="utf-8") as stream:
            samples = list(csv.DictReader(stream))
        self.assertEqual({row["edge_status"] for row in samples}, {"inactive"})
        self.assertEqual(len({row["linked_leaf_sha256"] for row in samples}), 1)
        for stat in ("paired_ratio", "median_paired_ratio"):
            self.assertTrue(all(row[f"{stat}_{ARM64_EDGE_ON}/{ARM64_EDGE_OFF}"] == "" for row in samples))
        ratios = self.report["inputs"]["200"]["blocks"][0]["paired_ratios"]
        key = f"{ARM64_EDGE_ON}/{ARM64_EDGE_OFF}"
        ratios[key] = 2.0
        self.save()
        with self.assertRaisesRegex(ValueError, "paired ratios: unexpected fields"):
            verify(self.capture, arm64_edges=True)
        del ratios[key]
        self.report["arm64_edges"]["status"] = "active"
        self.save()
        with self.assertRaisesRegex(ValueError, "edge activity mismatch"):
            verify(self.capture, arm64_edges=True)

    def test_arm64_edges_verifies_untimed_and_requires_requested_panel(self):
        with self.assertRaisesRegex(ValueError, "expected an ARM64 edges panel"):
            verify(self.capture, arm64_edges=True)
        self.edge_capture(verify_only=True)
        self.assertEqual(verify(self.capture, verify_only=True, arm64_edges=True), [])

    def test_arm64_edges_rejects_unmatched_flags_and_invalid_load(self):
        self.edge_capture()
        arm = self.report["builds"][ARM64_EDGE_ON]
        block = self.report["inputs"]["200"]["blocks"][0]
        for record, key, replacement, message in (
            (self.report["arm64_edges"], "host_arch", "x86_64", "requires a native AArch64 host"),
            (self.report["cc"], "target", "x86_64-apple-darwin", "requires an AArch64 Clang target"),
            (arm["env"], "BENDER_WPO_MACHINE_NAN_CHAIN", "0", "wrong build"),
            (arm["env"], "BENDER_WPO_ARM64_EDGE_MOVES", "0", "wrong build"),
            (block, "load_before", [0, -1, 2], "invalid load_before"),
        ):
            with self.subTest(key=key):
                original = record[key]
                record[key] = replacement
                self.save()
                with self.assertRaisesRegex(ValueError, message):
                    verify(self.capture, self.csv)
                record[key] = original
        self.assertFalse(self.csv.exists())

    def test_arm64_edges_rechecks_exact_stdout_and_forced_refusal(self):
        self.edge_capture()
        entry = self.report["inputs"]["200"]
        sample = entry["probes"][ARM64_EDGE_ON]["forced"]
        for record, key in ((entry["stdout"], ARM64_EDGE_OFF), (sample, "stdout"),
                            (entry["blocks"][0]["stdout"], ARM64_EDGE_ON)):
            with self.subTest(record=record, key=key):
                path = self.capture / record[key]["file"]
                pbm = path.read_bytes()
                path.write_bytes(pbm[:-1] + bytes([pbm[-1] ^ 1]))
                record[key] = artifact(path)
                self.save()
                with self.assertRaisesRegex(ValueError, "PBM mismatch"):
                    verify(self.capture, self.csv)
                path.write_bytes(pbm)
                record[key] = artifact(path)
        path = self.capture / sample["sites"]["file"]
        sites = json.loads(path.read_bytes())
        sites["sites"][0]["machine_misses"] = 0
        sample["entry_sites"] = []
        path.write_text(json.dumps(sites))
        sample["sites"] = artifact(path)
        self.save()
        with self.assertRaisesRegex(ValueError, "unexpected mandel-iter machine_misses"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())

    def test_arm64_edges_rejects_linked_change_without_emitted_change(self):
        self.edge_capture("inactive", verify_only=True)
        for label in (ARM64_EDGE_ON, f"probe-{ARM64_EDGE_ON}"):
            path = self.capture / f"{label}.disassembly"
            build = self.report["builds"][label]
            disassembly = path.read_text().replace("fadd\td0, d0, d1", "fadd\td0, d0, d2")
            path.write_text(disassembly)
            build["disassembly"] = artifact(path)
            build["linked_arm64"] = linked_capture_arm64(disassembly, build["plan"], label)
            self.save()
            message = "physical leaf differs between probe and timed images" if label == ARM64_EDGE_ON else (
                "ARM64 edge change differs between generated and linked leaves")
            with self.assertRaisesRegex(RuntimeError, message):
                verify(self.capture, verify_only=True, arm64_edges=True)


if __name__ == "__main__":
    unittest.main()
