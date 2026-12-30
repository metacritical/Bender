"""AI-authored unit checks for the linked AOT loop comparison runner."""
from collections import Counter
from contextlib import redirect_stderr
from io import StringIO
from itertools import permutations
from pathlib import Path
import unittest
from unittest.mock import patch

from wpo_aot_loops import (
    AOT_ARMS, ARM64_ARMS, PEER_ARMS, PREDICATE_ARMS, aot_settings, linked_arm64, main, orders,
    recovery_execution, recovery_plans,
)


class AotLoopComparison(unittest.TestCase):
    def test_serial_order_balance(self):
        for arms in (AOT_ARMS + PEER_ARMS, AOT_ARMS + ARM64_ARMS + PEER_ARMS,
                     AOT_ARMS + PREDICATE_ARMS + PEER_ARMS):
            with self.subTest(arms=arms):
                blocks = list(orders(arms))
                self.assertEqual(len(blocks), 2 * len(arms))
                self.assertEqual(len({tuple(block) for block in blocks}), len(blocks))
                for block in blocks:
                    self.assertCountEqual(block, arms)
                for position in zip(*blocks):
                    self.assertEqual(Counter(position), dict.fromkeys(arms, 2))
                adjacent = Counter(pair for block in blocks for pair in zip(block, block[1:]))
                self.assertEqual(adjacent, dict.fromkeys(permutations(arms, 2), 2))
        self.assertEqual(next(orders()), ["native", "wpo", "chez", "machine", "sbcl", "trained", "c"])

    def test_cli_defaults_and_independent_options(self):
        for arm64 in (False, True):
            for nan_chain in (False, True):
                for verify_only in (False, True):
                    with patch("wpo_aot_loops.measure") as measure:
                        argv = ["--out", "new-output"]
                        for enabled, flag in ((arm64, "--arm64"), (nan_chain, "--nan-chain"),
                                              (verify_only, "--verify-only")):
                            if enabled:
                                argv.append(flag)
                        main(argv)
                        measure.assert_called_once_with(
                            Path("new-output").resolve(), 64 if verify_only else 512, verify_only,
                            arm64=arm64, nan_chain=nan_chain, fast=False, copies=False, recovery=False, predicates=False,
                        )

    def test_recovery_cli(self):
        argv = ["--out", "new-output", "--recovery"]
        for extras, error in (([], "--recovery requires --arm64"),
                              (["--arm64", "--copies"], "--recovery cannot be combined with --copies")):
            stderr = StringIO()
            with patch("wpo_aot_loops.measure") as measure, redirect_stderr(stderr):
                with self.assertRaises(SystemExit) as raised:
                    main(argv + extras)
                self.assertEqual(raised.exception.code, 2)
                self.assertIn(error, stderr.getvalue())
                measure.assert_not_called()
        with patch("wpo_aot_loops.measure") as measure:
            main(argv + ["--arm64", "--nan-chain", "--fast", "--verify-only"])
            measure.assert_called_once_with(Path("new-output").resolve(), 64, True, arm64=True,
                                            nan_chain=True, fast=True, copies=False, recovery=True, predicates=False)

    def test_predicate_arms(self):
        with patch("wpo_aot_loops.measure") as measure:
            main(["--out", "pred", "--predicates"])
            self.assertTrue(measure.call_args.kwargs["predicates"])
            with redirect_stderr(StringIO()), self.assertRaises(SystemExit):
                main(["--out", "pred", "--predicates", "--arm64"])
            self.assertEqual(measure.call_count, 1)
        for arm in PREDICATE_ARMS:
            self.assertEqual(aot_settings(arm, False),
                             {"BENDER_WPO_AOT_MACHINE": "1", "BENDER_WPO_MACHINE_PREDICATES": "1"})

    def test_codegen_settings(self):
        for arm in AOT_ARMS + ARM64_ARMS:
            for nan_chain in (False, True):
                physical = arm in ARM64_ARMS
                machine = arm in ("machine", "trained") or physical
                with self.subTest(arm=arm, nan_chain=nan_chain):
                    expected = {"BENDER_WPO_AOT_MACHINE": str(int(machine))}
                    if physical:
                        expected["BENDER_WPO_AOT_MACHINE_ARM64"] = "1"
                    if machine and nan_chain:
                        expected["BENDER_WPO_MACHINE_NAN_CHAIN"] = "1"
                    self.assertEqual(aot_settings(arm, nan_chain), expected)
                    for fast, copies in ((True, False), (False, True), (True, True)):
                        variant = expected.copy()
                        if physical and fast:
                            variant["BENDER_WPO_MACHINE_ARM64_FAST"] = "1"
                        if physical and copies:
                            variant["BENDER_WPO_MACHINE_COPIES"] = "1"
                        self.assertEqual(aot_settings(arm, nan_chain, fast, copies), variant)
                    if machine:
                        expected.update(BENDER_WPO_AOT_RECOVERY="1", BENDER_WPO_NOTES="1")
                    self.assertEqual(aot_settings(arm, nan_chain, recovery=True), expected)

    def test_full_recovery_recipes(self):
        log = """wpo-machine-recovery 1 reduction slots=2
wpo-machine-frame 1 reduction return=7 polls=1 weighted=0
"""
        generated = """static int machine_fn_1(MachineRun *run, unsigned depth, double arg_0, double *result) {
    if (bender_native_view_poll(&run->view)) {
        run->frame[0] = bender_wrap_number(v0);
        run->frame[1] = v11;
        return -7;
    }
}
"""
        ids = {"reduction": "1"}
        self.assertEqual(recovery_plans(log, generated, ids, "probe-machine"), {
            "reduction": {"id": "1", "slots": 2, "polls": {6: ["bender_wrap_number(v0)", "v11"]}},
        })
        with self.assertRaisesRegex(RuntimeError, "expected full recovery declarations"):
            recovery_plans(log.replace("1 reduction slots", "2 reduction slots"), generated, ids, "probe-machine")
        with self.assertRaisesRegex(RuntimeError, "incomplete recovery map at PC 6"):
            recovery_plans(log, generated.replace("frame[1]", "frame[0]"), ids, "probe-machine")
        with self.assertRaisesRegex(RuntimeError, "did not emit 2 complete recovery maps"):
            recovery_plans(log.replace("polls=1", "polls=2"), generated, ids, "probe-machine")

    def test_scheduled_recovery_evidence(self):
        plans = {"reduction": {"polls": {6: ["v0"], 8: ["v1"]}}}
        site = dict(name="reduction", pc=6, op="JOP_JUMP", machine_hits=0, machine_misses=0,
                    machine_recoveries=2, interrupts=3)
        other = dict(site, pc=8, machine_recoveries=1)
        self.assertEqual(recovery_execution([site, other], plans, 3, "machine"), {
            "reduction": {6: 2, 8: 1},
        })
        forced = dict(site, pc=0, machine_recoveries=0, machine_misses=3)
        self.assertEqual(recovery_execution([forced], plans, 3, "machine", forced=True), {
            "reduction": {6: 0, 8: 0},
        })
        with self.assertRaisesRegex(RuntimeError, "planned jump"):
            recovery_execution([dict(site, pc=7), other], plans, 3, "machine")
        with self.assertRaisesRegex(RuntimeError, "planned jump"):
            recovery_execution([dict(site, interrupts=1), other], plans, 3, "machine")
        with self.assertRaisesRegex(RuntimeError, "incomplete scheduled recovery evidence"):
            recovery_execution([dict(site, machine_recoveries=3)], plans, 3, "machine")
        with self.assertRaisesRegex(RuntimeError, "unexpected scheduled machine event"):
            recovery_execution([site, other], plans, 3, "machine", forced=True)

    def test_linked_physical_targets(self):
        # A private Mach-O leaf can be unnamed, while ELF disassembly may
        # show its internal label and print branch destinations without 0x.
        disassembly = """
0000000000000100 <_nx_1>:
100: bl 0x110 <_nx_machine_1>
0000000000000110 <_nx_machine_1>:
110: bl 0x120
114: ret
120: mov x17, #0x10 ; =16
124: sub sp, sp, x17
128: ldp x1, x2, [x0, #0x8]
12c: ldr x3, [x0, #0x18]
130: mov w4, wzr
134: ret
0000000000000200 <nx_2>:
200: bl 220 <Lnx_arm64_2_raw>
204: ret
0000000000000220 <Lnx_arm64_2_raw>:
220: ldp x1, x2, [x0, #8]
224: ldr x3, [x0, #24]
228: mov w4, wzr
22c: ret
"""
        ids = {"reduction": "1", "midpoint": "2"}
        evidence = linked_arm64(disassembly, ids)
        self.assertEqual(evidence["reduction"]["caller"], "nx_machine_1")
        self.assertEqual(evidence["reduction"]["call"], "0x110")
        self.assertEqual(evidence["reduction"]["target"], "0x120")
        self.assertEqual(evidence["midpoint"]["caller"], "nx_2")
        self.assertEqual(evidence["midpoint"]["call"], "0x200")
        self.assertEqual(evidence["midpoint"]["target"], "0x220")
        with self.assertRaisesRegex(RuntimeError, "expected one linked physical call"):
            linked_arm64(disassembly.replace("100: bl", "100: b"), ids)
        with self.assertRaisesRegex(RuntimeError, "expected one linked physical call"):
            linked_arm64(disassembly.replace("mov w4, wzr", "nop"), ids)
        with self.assertRaisesRegex(RuntimeError, "shared physical call targets"):
            linked_arm64(disassembly.replace("200: bl 220", "200: bl 120"), ids)

    def test_linked_physical_recovery(self):
        disassembly = """
0000000000000100 <_nx_1>:
 100: bl 0x120
 104: ret
 120: ldp x1, x2, [x0, #0x8]
 124: ldr x3, [x0, #0x18]
 128: mov w4, wzr
 12c: ldr w16, [x3]
 130: subs w16, w16, #0x1
 134: str w16, [x3]
 138: b.gt 0x15c
 13c: ldr x17, [x0, #0x20]
 140: fmov x16, d16
 144: str x16, [x17]
 148: ldr x16, [sp, #0x8]
 14c: str x16, [x17, #0x8]
 150: mov w16, #-0x7 ; =-7
 154: stp w16, w4, [x0]
 158: fmov d0, xzr
 15c: b 0x160
 160: ret
"""
        ids = {"reduction": "1"}
        plans = {"reduction": {"slots": 2, "polls": {6: ["v0", "v1"]}}}
        for assembly in (disassembly, disassembly.replace("mov w16, #-0x7", "movn w16, #6")):
            self.assertEqual(linked_arm64(assembly, ids, plans)["reduction"]["recovery"], {
                6: {"address": "0x13c", "slot_offsets": [0, 8]},
            })
        with self.assertRaisesRegex(RuntimeError, "differ from plan"):
            linked_arm64(disassembly.replace("#-0x7", "#-0x8"), ids, plans)
        with self.assertRaisesRegex(RuntimeError, "incomplete frame"):
            linked_arm64(disassembly.replace("[x17, #0x8]", "[x17]"), ids, plans)
        with self.assertRaisesRegex(RuntimeError, "missing the shadow countdown"):
            linked_arm64(disassembly.replace("str w16, [x3]", "nop"), ids, plans)
        with self.assertRaisesRegex(RuntimeError, "did not publish"):
            linked_arm64(disassembly.replace("stp w16, w4, [x0]", "nop"), ids, plans)


if __name__ == "__main__":
    unittest.main()
