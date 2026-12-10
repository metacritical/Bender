"""AI-authored offline checks for clock-only probe records."""
import unittest

from hex_clock_probe import parse_probe


class ProbeRecords(unittest.TestCase):
    def test_integer_clocks_and_advertised_resolution(self):
        raw = (b'hex-clock-v1 c 2048 1000000000 42 2000\n'
               b'hex-clock-res-v1 c 1000\nhex-clock-v1 sbcl 2048 1000000 1 4\n')
        records = parse_probe(raw,('c','sbcl'))
        self.assertEqual(records['c']['min_positive_ns'],'42')
        self.assertEqual(records['c']['advertised_resolution_ns'],1000)
        self.assertEqual(records['sbcl']['min_positive_ns'],'1000')

    def test_fractional_double_step(self):
        record = parse_probe(b'hex-clock-v1 bender-double 2048 1000000000 41.125000000000 70\n',
                             ('bender-double',))
        self.assertEqual(record['bender-double']['min_positive_ns'],'329/8')

    def test_malformed_or_unusable_records(self):
        raw = b'hex-clock-v1 rust 2048 1000000000 42 2000\n'
        for altered in (b'',raw+raw,raw[:-1],raw.replace(b'\n',b'\r\n'),raw.replace(b'rust',b'julia'),
                        raw.replace(b'2048',b'2047'),raw.replace(b'1000000000',b'1000000'),
                        raw.replace(b' 42 ',b' 0 '),raw.replace(b' 42 ',b' -1 '),
                        raw.replace(b' 42 ',b' 100000 '),raw.replace(b' 42 ',b' 42.500000000000 '),
                        raw.replace(b'2000',b'2049'),raw.replace(b'2000',b'0')):
            with self.subTest(record=altered),self.assertRaises(ValueError):
                parse_probe(altered,('rust',))

    def test_c_resolution_requires_separate_bounded_record(self):
        raw = b'hex-clock-v1 c 2048 1000000000 42 2048\n'
        for tail in (b'',b'hex-clock-res-v1 c 0\n',b'hex-clock-res-v1 c 100000\n',
                     b'hex-clock-res-v1 rust 1\n'):
            with self.subTest(tail=tail),self.assertRaises(ValueError):
                parse_probe(raw+tail,('c',))


if __name__ == '__main__':
    unittest.main()
