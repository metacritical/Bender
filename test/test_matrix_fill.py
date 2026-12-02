"""AI-authored checks that the opt-in transform leaves all other source intact."""
from pathlib import Path
import runpy
import subprocess
import tempfile
import unittest


MICRO = Path(__file__).resolve().parents[1] / "bench/micro"
TRANSFORM = runpy.run_path(str(MICRO / "aot-parity/fill.py"))["transform"]
CANONICAL = MICRO / "upstream/bender/perf.ben"
ROW_OFFSET_PATCH = MICRO / "matrix-index/index.patch"


def matrix_parts(text):
    before, matrix = text.split("\n(defn buffer-rand! ", 1)
    fills, after = matrix.split("\n# ---------------------------------------------------------------- print ---", 1)
    return before, fills, after


class MatrixFillTransformTest(unittest.TestCase):
    def test_canonical_and_row_offset(self):
        with tempfile.TemporaryDirectory() as temp:
            row_offset = Path(temp) / "row-offset.ben"
            subprocess.run(
                ["patch", "-f", "-F", "0", "-s", "-o", row_offset, CANONICAL, ROW_OFFSET_PATCH],
                check=True,
            )
            for path in (CANONICAL, row_offset):
                with self.subTest(path=path.name):
                    source = path.read_text()
                    result = TRANSFORM(source)
                    before, fills, after = matrix_parts(source)
                    new_before, new_fills, new_after = matrix_parts(result)
                    self.assertEqual((before, after), (new_before, new_after))
                    self.assertIn("(buffer/push-rng-float64 buf rng chunk)", new_fills)
                    self.assertIn("(buffer/push-zero-float64 c chunk)", new_fills)
                    self.assertEqual(new_fills.count("(min left 4096)"), 2)
                    self.assertNotIn("buffer/push-float64", new_fills)
                    for unchanged in ("(defn randmatmul", "(cblas_dgemm"):
                        self.assertEqual(
                            fills.split(unchanged, 1)[1].splitlines()[0],
                            new_fills.split(unchanged, 1)[1].splitlines()[0],
                        )
                    self.assertTrue(new_fills.endswith("  (ffi/read :double c 0))\n"))

    def test_rejects_missing_ambiguous_or_already_transformed_source(self):
        source = CANONICAL.read_text()
        for wrong in ("", source + source, TRANSFORM(source)):
            with self.assertRaises(ValueError):
                TRANSFORM(wrong)


if __name__ == "__main__":
    unittest.main()
