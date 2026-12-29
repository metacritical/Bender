"""AI-authored deterministic regressions for offline loop-layout exports."""

from contextlib import redirect_stdout
from io import StringIO
from itertools import permutations, product
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bench"))
from wpo_layout import FINITE_INDEX_SWITCH, WORKLOADS, finite_index_evidence, kernel_body
from wpo_layout_report import samples


REVISION = "1234567890abcdef" * 2 + "12345678"
OMIT = object()


def layout_report(mode):
    nested = mode == "nested"
    finite_index = mode == "finite-index"
    base, candidate = {
        "reuse": ("on", "reuse"), "local": ("reuse", "local"),
        "poll": ("local", "view"), "nested": ("reuse", "local"),
        "finite-index": ("local", "proven"),
    }[mode]
    arms = ("off", base, candidate, "c")
    kernel_source = "layout-nested" if nested else "layout-indexed"
    source = f"{kernel_source}.ben"
    driver = f"{kernel_source}-driver.ben"
    report = {
        "schema": 1, "revision": REVISION, "reuse_indices": True,
        "indices": "alternating", "verify_only": False,
        "source_sha256": {source: "a" * 64, driver: "b" * 64},
        "workloads": {name: dict(data, iterations=data["n"] * data["calls"])
                      for name, data in WORKLOADS.items()},
        "builds": {}, "checksums": {}, "probes": {}, "blocks": [], "median_ms": {},
    }
    if mode != "reuse":
        report["local_frame"] = True
    if mode in ("poll", "nested", "finite-index"):
        report["poll_view"] = mode == "poll"
    if finite_index:
        report.update(finite_index=True, multi_header=False)
    if nested:
        report["multi_header"] = True
        report["partial_groups"] = {
            str(length): dict.fromkeys(("vm", *arms), f"{length:016x}") for length in (0, 1, 3, 5, 6, 9)
        }
    c_flags = ["-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off", "-DLAYOUT_INDEXED"]
    if nested:
        c_flags.append("-DLAYOUT_NESTED")
    report["builds"]["c"] = {"argv": ["cc", *c_flags, "/checkout/bench/aot-loops/layout.c", "-o", "/run/c"]}
    if finite_index:
        report["builds"]["c"]["environment"] = {}
    for arm, telemetry in product(arms[:3], (False, True)):
        label = f"probe-{arm}" if telemetry else arm
        guards, reused = {"off": (0, 0), "on": (11, 0), "proven": (0, 9)}.get(arm, (2, 9))
        env = {
            "BENDER_WPO_LOOP_ARRAY": str(int(nested or arm != "off")),
            "BENDER_WPO_LOOP_INDEX_REUSE": str(int(nested or arm not in ("off", "on"))),
            "BENDER_WPO_SITES": str(int(telemetry)),
        }
        build = dict(
            argv=["/build/bender", "build", f"/run/{driver}", "--production", "--no-pgo",
                  "--no-incremental", "--no-jit", "-o", f"/run/{label}"],
            environment=env, executor=dict(id=1, kind=None if arm == "off" else "loop-array"),
            index_guards=guards, reused_guards=reused,
        )
        if mode != "reuse":
            build["local_frames"] = int(arm in ("local", "view", "proven"))
            env["BENDER_WPO_LOOP_LOCAL_FRAME"] = str(build["local_frames"])
        if mode in ("poll", "nested", "finite-index"):
            build["poll_views"] = int(arm == "view")
            env["BENDER_WPO_LOOP_POLL_VIEW"] = str(build["poll_views"])
        if nested:
            env["BENDER_WPO_LOOP_MULTI_HEADER"] = str(int(arm != "off"))
            build.update(loop_polls=2 * int(arm != "off"), backedge_pcs=[17, 53])
        if finite_index:
            env["BENDER_WPO_LOOP_MULTI_HEADER"] = "0"
            env["BENDER_WPO_LOOP_FINITE_INDEX"] = "1" if arm == "proven" else "0"
            casts = 2 if arm == "proven" else 0
            build.update(proven_indices=casts, unchecked_index_casts=casts, index_branches=guards,
                         generated_sha256=("d" if arm == "proven" else "c") * 64)
        report["builds"][label] = build

    elapsed = dict(zip(arms, (4.0, 3.0, 2.0, 1.0)))
    for workload_index, (name, data) in enumerate(WORKLOADS.items(), 1):
        expected = f"{workload_index:016x}"
        probe_bits = f"{workload_index + 16:016x}"
        report["checksums"][name] = dict.fromkeys(("vm", *arms, *(f"{arm}-forced" for arm in arms[:3])), expected)
        probes = dict(vm_bits=probe_bits, c_bits=probe_bits, allocations_saved=2 * data["probe_calls"])
        for arm in (*arms[:3], "forced", f"{candidate}_forced"):
            forced = arm == "forced" or arm.endswith("_forced")
            ops = (data["n"] + 2) * data["probe_calls"]
            kernel = None if forced else dict(id=1, name="layout-pair", entries=data["probe_calls"],
                                              ops=ops, vm_exits=0, chained_calls=0)
            allocations = 20 + (probes["allocations_saved"] if forced or arm == "off" else 0)
            profile = f"probe-{name}-{arm.replace('_', '-')}.json"
            probes[arm] = dict(bits=probe_bits, kernel=kernel, allocations=allocations,
                               profile=profile, sites=profile + ".sites.json",
                               native_ops=0 if forced else ops + 1, requested_bytes=allocations * 16)
        report["probes"][name] = probes
        report["median_ms"][name] = elapsed.copy()
    for workloads, order in product(permutations(WORKLOADS), permutations(arms)):
        timings = {name: {arm: dict(bits=report["checksums"][name]["vm"], ms=elapsed[arm]) for arm in order}
                   for name in workloads}
        report["blocks"].append(dict(workload_order=workloads, order=order, samples=timings))
    return report


class LayoutReport(unittest.TestCase):
    def rows(self, report):
        with redirect_stdout(StringIO()):
            return list(samples(json.loads(json.dumps(report))))

    def reject(self, report, case, path, value, error):
        with self.subTest(case=case, path=path):
            target = report
            for key in path[:-1]:
                target = target[key]
            if value is OMIT:
                del target[path[-1]]
            else:
                target[path[-1]] = value
            with self.assertRaisesRegex(RuntimeError, error):
                self.rows(report)

    def test_nested_sample_rows(self):
        rows = self.rows(layout_report("nested"))
        self.assertEqual(len(rows), 384)
        self.assertEqual(rows[0], (REVISION, "nested-short", 8, 65536, 1, 1, 1,
                                   "off", "4.000000", "0000000000000001"))
        self.assertEqual(rows[-1], (REVISION, "nested-long", 512, 1024, 48, 1, 4,
                                    "off", "4.000000", "0000000000000002"))

    def test_historical_sample_rows(self):
        for mode, arms in (("reuse", ("off", "on", "reuse", "c")),
                           ("local", ("off", "reuse", "local", "c")),
                           ("poll", ("off", "local", "view", "c"))):
            with self.subTest(mode=mode):
                report = layout_report(mode)
                rows = self.rows(report)
                self.assertEqual(len(rows), 384)
                self.assertEqual({row[1] for row in rows}, {"short", "long"})
                self.assertEqual(tuple(row[7] for row in rows[:4]), arms)
                self.assertEqual([row[8] for row in rows[:4]], ["4.000000", "3.000000", "2.000000", "1.000000"])
                report["multi_header"] = False
                self.assertEqual(self.rows(report), rows)

    def test_finite_index_sample_rows(self):
        rows = self.rows(layout_report("finite-index"))
        self.assertEqual(len(rows), 384)
        self.assertEqual({row[1] for row in rows}, {"finite-index-short", "finite-index-long"})
        self.assertEqual(tuple(row[7] for row in rows[:4]), ("off", "local", "proven", "c"))
        self.assertEqual(rows[-1], (REVISION, "finite-index-long", 512, 1024, 48, 1, 4,
                                    "off", "4.000000", "0000000000000002"))

    def test_finite_index_generated_evidence(self):
        source = b"""
static BenderNativeStep nx_1(void) {
  /* WPO loop array proven index at PC 24. */
  /*
  int index24 = (int)bender_unwrap_number(r[3]);
  if ((unsigned) index24 >= 2u) return 0;
  */
  int index25 = nx_loop_array_index(r[3], 2);
  if ((unsigned) index25 >= 2u) return 0;
}
static const BenderNativeCode nx_1_code = {};
static BenderNativeStep nx_2(void) {
  /* WPO loop array proven index at PC 24. */
  int index24 = (int)bender_unwrap_number(r[3]);
  /* WPO loop array proven index at PC 30. */
  int index30 = (int)bender_unwrap_number(r[4]);
}
static const BenderNativeCode nx_2_code = {};
"""
        self.assertEqual(finite_index_evidence(kernel_body(source, "1")),
                         dict(proven_indices=1, unchecked_index_casts=0, index_branches=1))
        self.assertEqual(finite_index_evidence(kernel_body(source, "2")),
                         dict(proven_indices=2, unchecked_index_casts=2, index_branches=0))

    def test_finite_index_mode_cannot_be_mislabelled(self):
        for value in (False, OMIT, 0):
            self.reject(layout_report("finite-index"), "mode", ("finite_index",), value, "finite.index")
        for flag in ("poll_view", "multi_header"):
            self.reject(layout_report("finite-index"), "conflicting mode", (flag,), True, "wrong finite-index")
        for mode in ("reuse", "local", "poll", "nested"):
            self.reject(layout_report(mode), "wrong experiment", ("finite_index",), True, "finite-index")

        markers = (
            (("builds", "probe-proven"), {}),
            (("builds", "local", "environment", FINITE_INDEX_SWITCH), "1"),
            (("builds", "probe-off", "proven_indices"), 0),
            (("builds", "probe-local", "unchecked_index_casts"), 0),
            (("probes", "long", "proven_forced"), {}),
            (("checksums", "short", "proven-forced"), "0000000000000001"),
            (("environment",), {FINITE_INDEX_SWITCH: "1"}),
        )
        for path, value in markers:
            self.reject(layout_report("local"), "finite-index marker", path, value, "undeclared .*finite-index")
        report = layout_report("poll")
        rows = self.rows(report)
        report["finite_index"] = False
        for arm in ("off", "local", "view", "probe-off", "probe-local", "probe-view"):
            report["builds"][arm]["environment"][FINITE_INDEX_SWITCH] = "0"
        self.assertEqual(self.rows(report), rows)

    def test_finite_index_build_receipts(self):
        cases = (
            (("source_sha256", "layout-indexed-driver.ben"), OMIT, "finite-index source hashes"),
            (("builds", "c", "argv", 5), "-DLAYOUT_NESTED", "finite-index C build"),
            (("builds", "c", "argv", 3), "-ffast-math", "finite-index C build"),
            (("builds", "c", "argv", -3), "/alternate/layout.c", "finite-index C build"),
            (("builds", "c", "environment", FINITE_INDEX_SWITCH), "1", "finite-index C build"),
            (("builds", "probe-proven"), OMIT, "finite-index build labels"),
            (("builds", "local", "argv", 2), "/other/layout-indexed-driver.ben", "local: finite-index build inputs"),
            (("builds", "proven", "argv", 2), "/run/layout-driver.ben", "proven: finite-index build command"),
            (("builds", "probe-proven", "argv", -1), "/run/proven", "probe-proven: finite-index build command"),
            (("builds", "proven", "executor", "id"), 2, "proven: timed and probe executors differ"),
            (("builds", "probe-proven", "executor", "kind"), None, "probe-proven: finite-index executor"),
            (("builds", "off", "executor", "kind"), "loop-array", "off: finite-index executor"),
            (("builds", "local", "generated_sha256"), "invalid", "local: finite-index generated source hash"),
            (("builds", "proven", "generated_sha256"), "c" * 64, "identical guarded and proven sources"),
            (("builds", "probe-proven", "index_branches"), 2, "probe-proven: finite-index index_branches"),
            (("builds", "off", "environment", "BENDER_WPO_LOOP_ARRAY"), "1", "off: finite-index switches"),
            (("builds", "local", "environment", FINITE_INDEX_SWITCH), "1", "local: finite-index switches"),
            (("builds", "probe-local", "environment", "BENDER_WPO_LOOP_INDEX_REUSE"), "0", "probe-local: finite-index switches"),
            (("builds", "proven", "environment", "BENDER_WPO_LOOP_MULTI_HEADER"), "1", "proven: undeclared nested build"),
            (("builds", "proven", "environment", "BENDER_WPO_LOOP_POLL_VIEW"), "1", "proven: finite-index switches"),
            (("builds", "proven", "environment", FINITE_INDEX_SWITCH), OMIT, "proven: finite-index switches"),
            (("builds", "probe-proven", "environment", "BENDER_WPO_SITES"), "0", "probe-proven: finite-index switches"),
            (("builds", "probe-proven", "environment", "BENDER_NATIVE_FORCE_DEOPT"), "1", "probe-proven: finite-index switches"),
        )
        for path, value, error in cases:
            self.reject(layout_report("finite-index"), "build", path, value, error)
        for prefix, arm in product(("", "probe-"), ("local", "proven")):
            guarded = arm == "local"
            for field, invalid in (("index_guards", 0 if guarded else 2), ("reused_guards", 8),
                                   ("proven_indices", 2 if guarded else 0),
                                   ("unchecked_index_casts", 2 if guarded else 0),
                                   ("local_frames", True), ("poll_views", OMIT)):
                label = prefix + arm
                self.reject(layout_report("finite-index"), "kernel evidence", ("builds", label, field),
                            invalid, f"{label}: finite-index {field}")

    def test_finite_index_probe_and_timed_output(self):
        cases = (
            (("probes", "short", "proven", "kernel", "id"), 2, "short/proven: finite-index probe executor"),
            (("probes", "short", "proven", "kernel", "name"), "batch", "short/proven: finite-index probe executor"),
            (("probes", "short", "local", "kernel", "ops"), 2559, "short: execution"),
            (("probes", "long", "local", "kernel", "vm_exits"), 1, "long: execution"),
            (("probes", "long", "proven", "native_ops"), 0, "long/proven: finite-index probe work"),
            (("probes", "long", "proven_forced", "profile"), "probe-long-proven.json", "long/proven_forced: finite-index probe receipt"),
            (("probes", "long", "proven_forced", "kernel"), {}, "long: allocation or fallback"),
            (("probes", "long", "forced", "bits"), "aaaaaaaaaaaaaaaa", "long: probe output"),
            (("probes", "long", "view"), {}, "long: wrong finite-index probe labels"),
            (("checksums", "short", "local-forced"), OMIT, "short: output parity"),
            (("checksums", "short", "proven-forced"), "aaaaaaaaaaaaaaaa", "short: output parity"),
            (("checksums", "short", "vm"), "invalid", "short: invalid checksum bits"),
            (("blocks", 47, "samples", "long", "proven", "bits"), "aaaaaaaaaaaaaaaa", "long: block 48 proven output"),
            (("blocks", 47, "samples", "long", "c", "ms"), True, "long: block 48 c output"),
            (("blocks", 47), OMIT, "missing launch orders"),
        )
        for path, value, error in cases:
            self.reject(layout_report("finite-index"), "measurements", path, value, error)

    def test_nested_mode_cannot_be_downgraded(self):
        for value in (False, OMIT, 0):
            self.reject(layout_report("nested"), "mode", ("multi_header",), value, "nested|multi_header")

        # Each receipt is sufficient on its own to reject the downgrade.
        markers = (
            (("source_sha256", "layout-nested.ben"), "a" * 64),
            (("source_sha256", "layout-nested-driver.ben"), "b" * 64),
            (("builds", "c", "argv"), ["cc", "-DLAYOUT_NESTED"]),
            (("builds", "probe-local", "argv", 2), "/run/layout-nested-driver.ben"),
            (("builds", "reuse", "environment", "BENDER_WPO_LOOP_MULTI_HEADER"), "1"),
            (("builds", "off", "loop_polls"), 0),
            (("builds", "probe-off", "backedge_pcs"), [17, 53]),
            (("builds", "off", "environment"), dict(BENDER_WPO_LOOP_ARRAY="1", BENDER_WPO_LOOP_INDEX_REUSE="1")),
            (("partial_groups",), {}),
        )
        for path, value in markers:
            self.reject(layout_report("local"), "nested marker", path, value, "undeclared nested")

    def test_nested_build_receipts(self):
        argv = layout_report("nested")["builds"]["c"]["argv"]
        cases = (
            (("source_sha256", "layout-nested-driver.ben"), OMIT, "nested source hashes"),
            (("builds", "c", "argv", 6), "-DWRONG", "nested C build"),
            (("builds", "c", "argv"), [*argv[:-3], "-ULAYOUT_NESTED", *argv[-3:]], "nested C build"),
            (("builds", "c", "argv", -3), "/run/other.c", "nested C build"),
            (("builds", "c", "argv", -1), "/run/local", "nested C build"),
            (("builds", "local", "argv", 4), "--pgo", "local: nested build command"),
            (("builds", "off", "environment", "BENDER_WPO_LOOP_ARRAY"), "0", "off: nested switches"),
            (("builds", "probe-off", "environment", "BENDER_WPO_LOOP_INDEX_REUSE"), "0", "probe-off: nested switches"),
            (("builds", "off", "environment", "BENDER_WPO_LOOP_MULTI_HEADER"), OMIT, "off: nested switches"),
            (("builds", "probe-off", "environment", "BENDER_WPO_LOOP_MULTI_HEADER"), "1", "probe-off: nested switches"),
            (("builds", "reuse", "environment", "BENDER_WPO_SITES"), "1", "reuse: nested switches"),
            (("builds", "local", "argv", 2), "/run/layout-indexed-driver.ben", "local: nested build command"),
            (("builds", "probe-reuse", "argv", -1), "/run/reuse", "probe-reuse: nested build command"),
            (("builds", "off", "executor", "kind"), "loop-array", "off: nested executor"),
            (("builds", "probe-local", "executor", "kind"), None, "probe-local: nested executor"),
            (("builds", "off", "executor", "id"), 2, "off: timed and probe executors differ"),
            (("builds", "probe-reuse", "executor", "id"), 2, "reuse: timed and probe executors differ"),
            (("builds", "off", "loop_polls"), 2, "off: nested loop polls"),
            (("builds", "probe-local", "loop_polls"), 0, "probe-local: nested loop polls"),
            (("builds", "probe-off", "local_frames"), OMIT, "probe-off: missing nested frame"),
            (("builds", "reuse", "reused_guards"), 0, "reuse: unexpected guards"),
        )
        for path, value, error in cases:
            self.reject(layout_report("nested"), "build", path, value, error)

    def test_backedge_pcs_in_all_builds(self):
        for label in ("off", "reuse", "local", "probe-off", "probe-reuse", "probe-local"):
            for invalid in (OMIT, [], [17, 17], [-1, 53], [True, 53], [17, 53, 68]):
                self.reject(layout_report("nested"), "pc shape", ("builds", label, "backedge_pcs"),
                            invalid, f"{label}: invalid nested backedge PCs")
            self.reject(layout_report("nested"), "pc agreement", ("builds", label, "backedge_pcs"),
                        [17, 68], "nested backedge PCs differ from off")

    def test_partial_group_outputs(self):
        for path, value, error in (
            (("partial_groups",), OMIT, "partial-group lengths"),
            (("partial_groups", "5"), OMIT, "partial-group lengths"),
            (("partial_groups", "6"), OMIT, "partial-group lengths"),
            (("partial_groups", "4"), {}, "partial-group lengths"),
            (("partial_groups", "0", "vm"), None, "length 0: nested partial-group output"),
            (("partial_groups", "1", "off"), "0000000000000000", "length 1: nested partial-group output"),
            (("partial_groups", "3", "reuse"), OMIT, "length 3: nested partial-group output"),
            (("partial_groups", "5", "local"), "corrupt", "length 5: nested partial-group output"),
            (("partial_groups", "9", "c"), "0000000000000001", "length 9: nested partial-group output"),
        ):
            self.reject(layout_report("nested"), "partial groups", path, value, error)

    def test_nested_probe_and_timed_output(self):
        cases = (
            (("probes", "short", "off", "kernel"), None, "short/off: nested probe executor"),
            (("probes", "short", "off", "kernel", "name"), "batch", "short/off: nested probe executor"),
            (("probes", "short", "off", "kernel", "id"), 2, "short/off: nested probe executor"),
            (("probes", "short", "off", "kernel", "entries"), 0, "short/off: nested probe work"),
            (("probes", "short", "off", "kernel", "ops"), 0, "short/off: nested probe work"),
            (("probes", "long", "off", "native_ops"), 1, "long/off: nested probe work"),
            (("probes", "long", "reuse", "kernel", "id"), 2, "long/reuse: nested probe executor"),
            (("probes", "long", "local", "kernel", "ops"), 2055, "long: execution"),
            (("probes", "long", "forced", "kernel"), {}, "long: allocation or fallback"),
            (("probes", "long", "local_forced", "allocations"), 20, "long: allocation or fallback"),
            (("probes", "long", "allocations_saved"), 7, "long: allocation or fallback"),
            (("probes", "long", "off", "profile"), "probe-short-off.json", "long/off: nested probe receipt"),
            (("probes", "short", "off", "bits"), "aaaaaaaaaaaaaaaa", "short: probe output"),
            (("checksums", "short", "vm"), "invalid", "short: invalid checksum bits"),
            (("checksums", "short", "off-forced"), "aaaaaaaaaaaaaaaa", "short: output parity"),
            (("blocks", 47, "samples", "long", "c", "bits"), "aaaaaaaaaaaaaaaa", "long: block 48 c output"),
        )
        for path, value, error in cases:
            self.reject(layout_report("nested"), "measurements", path, value, error)


if __name__ == "__main__":
    unittest.main()
