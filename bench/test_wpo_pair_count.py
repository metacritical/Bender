"""AI-authored checks of the pair benchmark's accounting and launch order."""
from collections import Counter
import unittest

from wpo_pair_count import ARMS, CHECKSUM, N, RET, check_counts, compare_bodies, orders, parse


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
        lines = [f"pair-count-census {name} {hits} 0 {hits * pc} " + f"{hits} " * pc + "0"
                 for name, (pc, _) in RET.items()]
        log = "\n".join(lines)
        self.assertEqual(set(check_counts(log.encode())), set(RET))
        for bad in (lines[0], log + "\n" + lines[0], log[:-1] + "1", log.replace(" 0 ", " 1 ", 1),
                    log.replace(str(hits), "0", 1), log.replace(str(3 * hits), "3", 1)):
            with self.assertRaises(ValueError):
                check_counts(bad.encode())

    def test_telemetry(self):
        timed = "NX_TICK(); NX_RETIRE(2);"
        probe = "bender_native_work_event(d,0,BENDER_WORK_MACHINE_HIT); " + timed
        compare_bodies(timed, probe)
        for a, b in ((timed, timed), (probe, probe), (timed, probe.replace("2", "1"))):
            with self.assertRaises(ValueError):
                compare_bodies(a, b)


if __name__ == "__main__":
    unittest.main()
