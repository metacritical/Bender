"""Reject missing or inconsistent SSA calls in semantic coverage.

AI-authored by OpenAI GPT-6.3 Astra.
"""
from contextlib import redirect_stderr
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import wpo_semantic_coverage as coverage
from wpo_semantic_coverage import check_array_entries, check_dispatch


class DispatchCoverage(unittest.TestCase):
    def setUp(self):
        common = dict(path=[], inputs=[0, 1], **{"callee-op": "const"})
        self.sites = [
            dict(common, id=2, kind="generic", reason="unknown-target"),
            dict(common, id=3, kind="private", target=[0]),
            dict(common, id=4, kind="boxed-target", target=[1], reason="unknown-effects"),
            dict(common, id=5, kind="builtin", intrinsic="length", proof="pair-lengths"),
        ]
        self.unit = {
            "source": "control",
            "definitions": [
                {"path": path, "capture": "verified", "ssa-rows": 6, "ops": {"call": calls, "const": 2}}
                for path, calls in (([], 4), ([0], 0), ([1], 0))
            ],
            "analysis": {
                "storage": {"status": "ok", "dispatch": self.sites},
                "semantic": {"lexical-call-targets": 2, "calls-without-lexical-target": 2},
            },
        }

    def test_all_dispositions(self):
        check_dispatch(self.unit)

    def test_guarded_array_candidates(self):
        self.sites[0].update(block=0, pc=4)
        fallback = {k: self.sites[0][k] for k in ("inputs", "kind", "reason", "block", "pc")}
        edge = dict(id=2, inputs=[0, 1], kind="guarded-array", pc=4, block=0, receiver=0,
                    guard="array", intrinsic="array-invoke", effects=["throw", "suspend", "unknown"],
                    fallback=fallback)
        slot = dict(guards=["array"], width="binary64", sites=1)
        entry = {"status": "ok", "guards": [0], "candidates": [edge], "slot-plan": slot}
        self.unit["definitions"] = self.unit["definitions"][:1]
        self.unit["definitions"][0].update({"ops": {"param": 1}, "array-entry": entry})
        check_array_entries(self.unit)
        for record, key, bad in [(edge, "pc", 7), (edge, "receiver", 1), (edge, "effects", []),
                                 (fallback, "kind", "private"), (slot, "sites", 0),
                                 (slot, "guards", ["number"]), (entry, "guards", [1]),
                                 (entry, "candidates", [edge, edge])]:
            with self.subTest(key=key):
                old, record[key] = record[key], bad
                with self.assertRaises(ValueError):
                    check_array_entries(self.unit)
                record[key] = old

    def test_missing_site(self):
        self.sites.pop()
        with self.assertRaisesRegex(ValueError, "inconsistent dispatch"):
            check_dispatch(self.unit)

    def test_semantic_disagreement(self):
        self.sites[1] = dict(self.sites[0], id=3)
        with self.assertRaisesRegex(ValueError, "inconsistent dispatch"):
            check_dispatch(self.unit)

    def test_bad_sites(self):
        for index, edit in [(0, dict(id=4)), (0, dict(inputs=[-1])), (0, dict(target=[])),
                            (1, dict(target=[8])), (1, dict(reason="open-entry")),
                            (2, dict(reason="unknown-target")), (3, dict(inputs=[0])),
                            (3, dict(proof="unknown"))]:
            with self.subTest(edit=edit):
                original = self.sites[index]
                self.sites[index] = dict(original, **edit)
                with self.assertRaises(ValueError):
                    check_dispatch(self.unit)
                self.sites[index] = original


class CapturedFrameCoverage(unittest.TestCase):
    """Check static capture emission evidence without Bender. AI-authored by OpenAI GPT-6.2 Sol Fast."""

    WORDS = b"static const uint32_t nx_4_words[] = {45,3};\n"
    DESCRIPTOR = (b"static const BenderNativeCode nx_4_code = "
                  b"{nx_4,nx_4_words,nx_4_constants,NULL,2,3,2,2,2,0,0,0};\n")
    LOG = ("wpo-machine-recovery 4 mandel-iter slots=3\n"
           "wpo-machine-frame 4 mandel-iter return=1 polls=1 weighted=0\n")
    NATIVE = WORDS + DESCRIPTOR + b"""\
#define NX_MACHINE_FRAME_4 1
static int machine_fn_4(MachineRun *run) {
}
static int nx_machine_4(BenderFiber *f, BenderFuncDef *d, Bender *s, int32_t *edges) {
    const BenderNativeCode *expected = &nx_4_code;
    if (code != expected ||
        d->bytecode_length != code->length ||
        memcmp(d->bytecode, code->words, sizeof(*code->words) * code->length)) return 0;
    /* WPO machine capture guard */
    { const BenderFuncEnv *env = frame->func->envs[0];
    }
}
#ifdef NX_MACHINE_FRAME_4
if (*pc == d->bytecode) {
  int status = nx_machine_4(f, d, s, &edges);
  if (status) {
    if (status < 0) { NX_EXIT(-1 - status,BENDER_NATIVE_INTERRUPT); }
  }
}
#endif
"""

    def test_captures_are_separate_from_ordinary_frames_and_local_spans(self):
        ordinary = (self.NATIVE.replace(b"_4", b"_9").replace(coverage.CAPTURE_GUARD, b"")
                    .replace(b"frame->func->envs[0]", b"NULL").replace(b"{45,3}", b"{44,3}"))
        local_c = b"/* WPO local binary64 storage */\nif (nx_12_span_4(s)) { }\n"
        local_log = ("wpo-local-numbers 12 local-work pc=4 resume=6 ssa=2\n"
                     "wpo-machine-span 12 local-work pc=4 resume=6\n")
        ordinary_log = self.LOG.replace("4 mandel-iter", "9 ordinary-loop") + local_log
        report = coverage.machine_emission(self.NATIVE + ordinary + local_c, self.LOG + ordinary_log,
                                           machine_captures=True)
        self.assertEqual([frame["id"] for frame in report["frames"]], [4, 9])
        self.assertEqual(len(report["captured-frames"]), 1)
        capture = coverage.check_mandel_capture(report)
        self.assertEqual(capture["recovery-slots"], 3)
        self.assertEqual(capture["original-words-sha256"], coverage.digest(b"45,3"))
        self.assertEqual(report["local-spans"], [{"id": 12, "name": "local-work", "pc": 4, "resume": 6}])
        ordinary_report = coverage.machine_emission(ordinary + local_c, ordinary_log)
        self.assertEqual(ordinary_report["local-spans"], report["local-spans"])
        self.assertNotIn("captured-frames", ordinary_report)

    def test_incomplete_or_wrong_capture_evidence_is_rejected(self):
        for old, new, error in (
                (coverage.CAPTURE_GUARD, b"", "capture guard marker"),
                (coverage.CAPTURE_GUARD, coverage.CAPTURE_GUARD * 2, "capture guard marker"),
                (b"machine_fn_4(", b"machine_fn_5(", "machine-frame log"),
                (b"NX_EXIT(-1 - status,BENDER_NATIVE_INTERRUPT);", b"", "recovery"),
                (b"memcmp(d->bytecode", b"memcmp(other->bytecode", "original-bytecode guard"),
                (b"d->bytecode_length != code->length", b"0", "original-bytecode guard"),
                (b"{45,3}", b"{44,3}", "original-bytecode guard"),
                (b"{nx_4,nx_4_words,", b"{nx_4,nx_5_words,", "original descriptor")):
            with self.subTest(old=old), self.assertRaisesRegex(ValueError, error):
                coverage.machine_emission(self.NATIVE.replace(old, new), self.LOG, machine_captures=True)
        recovery = self.LOG.splitlines(True)[0]
        for replacement in ("", "wpo-machine-recovery 4 other slots=3\n",
                            "wpo-machine-recovery 4 mandel-iter slots=2\n", recovery * 2):
            log = self.LOG.replace(recovery, replacement)
            with self.subTest(recovery=replacement), self.assertRaisesRegex(ValueError, "recovery"):
                coverage.machine_emission(self.NATIVE, log, machine_captures=True)
        with self.assertRaisesRegex(ValueError, "without machine-captures opt-in"):
            coverage.machine_emission(self.NATIVE, self.LOG)

    def test_only_the_panel_can_accept_a_named_mandel_refusal(self):
        report = coverage.machine_emission(b"", "wpo-machine-refused 4 mandel-iter :machine-c-recovery\n",
                                           machine_captures=True)
        self.assertIsNone(coverage.check_mandel_capture(report, allow_refusal=True))
        with self.assertRaisesRegex(ValueError, "expected one guarded mandel-iter"):
            coverage.check_mandel_capture(report)
        report["frame-refusal-diagnostics"] = ["9 another-loop :machine-c-recovery"]
        with self.assertRaisesRegex(ValueError, "expected one guarded mandel-iter"):
            coverage.check_mandel_capture(report, allow_refusal=True)

    def test_independent_control_compares_original_words_across_ids(self):
        def fake_emitter(cli, arguments, env, log):
            generated = arguments[-1]
            generated.mkdir()
            self.assertEqual(env["BENDER_WPO_MACHINE_I32"], "0")
            if env.get(coverage.CAPTURE_SWITCH) == "1":
                (generated / "native.c").write_bytes(self.NATIVE)
                return self.LOG
            self.assertNotIn(coverage.CAPTURE_SWITCH, env)
            (generated / "native-executors.txt").write_text("6 mandel-iter\n")
            (generated / "native.c").write_bytes(
                (self.WORDS + self.DESCRIPTOR).replace(b"nx_4", b"nx_6").replace(b"{45,3}", original))
            return ""

        settings = {coverage.CAPTURE_SWITCH: "1", "BENDER_WPO_MACHINE_I32": "1"}
        with tempfile.TemporaryDirectory() as folder, patch.object(coverage, "run_logged", fake_emitter):
            source = coverage.ROOT / "bench/benchmarksgame/mandelbrot.ben"
            original = b"{45,3}"
            report = coverage.mandel_capture_control(None, Path(folder) / "match", source, settings)
            self.assertEqual(report["on"]["captured-frames"][0]["id"], 4)
            original = b"{45,7}"
            with self.assertRaisesRegex(ValueError, "changed the original mandel-iter descriptor"):
                coverage.mandel_capture_control(None, Path(folder) / "mismatch", source, settings)

    def test_cli_opt_in_preserves_local_flags_and_requires_emission(self):
        local_flags = ["--local-numbers", "--loop-numbers", "--aot-local-numbers"]
        for flags in (["--machine-captures"], local_flags, [*local_flags, "--machine-captures"]):
            with self.subTest(flags=flags), patch.object(coverage, "panel") as panel:
                with patch("sys.argv", ["wpo_semantic_coverage.py", *flags]):
                    coverage.main()
                settings = panel.call_args.args[2]
                self.assertEqual(settings.get(coverage.CAPTURE_SWITCH),
                                 "1" if "--machine-captures" in flags else None)
                self.assertEqual(settings["BENDER_WPO_AOT_LOCAL_NUMBERS"],
                                 "1" if "--aot-local-numbers" in flags else "0")
        args = ["wpo_semantic_coverage.py", "--analysis-only", "--machine-captures"]
        with patch("sys.argv", args), redirect_stderr(io.StringIO()) as errors:
            with self.assertRaises(SystemExit):
                coverage.main()
        self.assertIn("--machine-captures requires native emission", errors.getvalue())


if __name__ == "__main__":
    unittest.main()
