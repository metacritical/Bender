"""Check debugger receipts for duplicated instructions and entry points.
AI-authored by OpenAI GPT-6.3 Astra."""
import unittest

from transactions import confirmed_offset

STOP = """* thread #1, stop reason = breakpoint 2.1
c`example:
->  0x1000abcd <+64>: msub   w3, w5, w1, w3
1: name = 'example', locations = 1, resolved = 1, hit count = 0
2: name = 'example', locations = 1, resolved = 1, hit count = 1
"""


class Breakpoints(unittest.TestCase):
    def test_later_copy(self):
        self.assertEqual(64, confirmed_offset(STOP, "example", "msub", [24, 64]))

    def test_entry(self):
        text = STOP.replace("2.1", "1.1").replace("+64", "+0").replace("msub", "stp")
        text = text.split("1: name")[0] + "1: name = 'example', locations = 1, resolved = 1, hit count = 1\n"
        self.assertEqual(0, confirmed_offset(text, "example", "entry", [0]))

    def test_unconfirmed(self):
        for old, new in [("2.1", "1.1"), ("hit count = 1", "hit count = 10"),
                         ("resolved = 1", "resolved = 0"), ("+64", "+24"),
                         ("msub", "fdiv"), ("c`example", "c`another"),
                         ("2: name", "3: name"), ("stop reason", "no stop")]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                confirmed_offset(STOP.replace(old, new), "example", "msub", [24, 64])


if __name__ == "__main__":
    unittest.main()
