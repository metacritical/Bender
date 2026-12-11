"""AI-authored differential tests; run via unittest discovery in this directory."""

import os
import unittest
from pathlib import Path

from run import ARMS, ROOT, oracle, sample


class BatchTest(unittest.TestCase):
    def test_wire(self):
        vm = Path(os.environ.get("FEATURE_BENDER", ROOT / "build/bender")).resolve()
        # Empty/singleton, unchanged input, first clip, multiple alternating clips,
        # and label offsets beyond what would fit in an unsigned 16-bit field.
        for n, passes in ((0, 1), (1, 0), (2, 0), (311, 0), (311, 1), (311, 2), (10000, 7)):
            expected, text_bytes = oracle(n, passes)
            if n == 10000:
                self.assertGreater(text_bytes, 65535)
            for arm in ARMS:
                with self.subTest(n=n, passes=passes, arm=arm):
                    sample(vm, arm, n, passes, expected)


if __name__ == "__main__":
    unittest.main()
