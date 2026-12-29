"""AI-authored unit checks for the linked AOT loop comparison runner."""
from collections import Counter
from itertools import permutations
from pathlib import Path
import unittest
from unittest.mock import patch

from wpo_aot_loops import AOT_ARMS, ARM64_ARMS, PEER_ARMS, aot_settings, linked_arm64, main, orders


class AotLoopComparison(unittest.TestCase):
    def test_serial_order_balance(self):
        for arms in (AOT_ARMS + PEER_ARMS, AOT_ARMS + ARM64_ARMS + PEER_ARMS):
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
                            arm64=arm64, nan_chain=nan_chain, fast=False, copies=False,
                        )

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


if __name__ == "__main__":
    unittest.main()
