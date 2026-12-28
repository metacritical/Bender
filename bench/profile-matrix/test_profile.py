"""AI-authored regression checks for the phase accounting and parity gate."""

from pathlib import Path
import struct
import tempfile
import unittest

from run import read_profile, verify


class ProfileTests(unittest.TestCase):
    def test_disjoint_phase_accounting_and_stage_status(self):
        marks = [str(i) for i in range(15)]
        bender_marks = marks[:9] + [str(i) for i in range(10, 16)] + ["9"]
        bender = read_profile("threads,8\ntimes," + ",".join(bender_marks), "bender", 1)["phases"]
        c = read_profile("blas,OpenBLAS\nthreads,1\ntimes," + ",".join(marks + ["0.5"]), "c", 1)["phases"]
        self.assertEqual(bender["library_dispatch"]["seconds"], [3])
        self.assertEqual(bender["data_conversion"]["status"], "absent")
        self.assertEqual(c["data_conversion"]["status"], "absent")
        self.assertEqual(c["library_dispatch"]["in"], "multiplication")
        self.assertEqual(c["deallocation"]["seconds"], [1.5])
        for arm, total in ((bender, 15), (c, 14.5)):
            self.assertEqual(sum(p["seconds"][0] for p in arm.values() if p["status"] == "measured"), total)

    def test_nonmonotonic_clock_is_rejected(self):
        invalid = [str(i) for i in range(15)] + ["0"]
        invalid[4] = "2"
        with self.assertRaisesRegex(ValueError, "nonmonotonic"):
            read_profile("blas,OpenBLAS\nthreads,1\ntimes," + ",".join(invalid), "c", 1)

    def test_verifies_input_bits_and_all_output_cells(self):
        a = struct.pack("<4d", 0.5, 0.25, 0.75, 0.5)
        b = struct.pack("<4d", 0.5, 0.125, 0.25, 0.75)
        product = (0.3125, 0.25, 0.5, 0.46875)
        with tempfile.TemporaryDirectory() as work:
            native, replay = Path(work) / "native.bin", Path(work) / "replay.bin"
            native.write_bytes(a + b + struct.pack("<4d", *product))
            replay.write_bytes(a + b + struct.pack("<4d", *product[:3], product[3] + 1e-14))
            self.assertTrue(verify(native, replay, 2)["inputs_bit_identical"])
            replay.write_bytes(b + a + struct.pack("<4d", *product))
            with self.assertRaisesRegex(ValueError, "different input"):
                verify(native, replay, 2)
            for invalid in (0.4, float("nan"), float("inf")):
                with self.subTest(invalid=invalid):
                    replay.write_bytes(a + b + struct.pack("<4d", *product[:3], invalid))
                    with self.assertRaisesRegex(ValueError, r"product mismatch at \(1, 1\)"):
                        verify(native, replay, 2)


if __name__ == "__main__":
    unittest.main()
