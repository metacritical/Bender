"""Deterministic adversarial tests; no runtime semantic claims."""
import copy
import hashlib
import json
from pathlib import Path
import random
import unittest

import proof
import verify

WORDS = json.loads(Path(__file__).with_name('fannkuch-core-words.json').read_text())


def jmp(pc, to):
    return (((to - pc) & 0xffffff) << 8) | 28


def branch(pc, to, op=29):
    return (((to - pc) & 0xffff) << 16) | op


class Tests(unittest.TestCase):
    def setUp(self):
        self.cert = proof.prove(WORDS)

    def test_positive(self):
        self.assertTrue(verify.verify(WORDS, self.cert))
        self.assertEqual(self.cert['predecessors'], [[18], [19]])

    def rejected(self, words):
        with self.assertRaises(ValueError):
            proof.prove(words)
        self.assertFalse(verify.verify(words, self.cert))
        # An attacker can update the digest; reject on independently rebuilt CFG,
        # opcode or site shape, not just the stale certificate hash.
        rebound = copy.deepcopy(self.cert)
        rebound['words_sha256_le'] = hashlib.sha256(
            b''.join(w.to_bytes(4, 'little') for w in words)).hexdigest()
        rebound['site_words'] = words[18:21]
        self.assertFalse(verify.verify(words, rebound))

    def test_branch_into_both_directions_and_debug(self):
        for pc in (0, 17, 22, 58):
            for dest in (19, 20):
                for encoder in (jmp, branch):
                    bad = WORDS.copy()
                    bad[pc] = encoder(pc, dest)
                    self.rejected(bad)
        for pc in (0, 18, 19, 20, 59):
            bad = WORDS.copy()
            bad[pc] |= 128
            self.rejected(bad)

    def test_wrong_push_or_callee(self):
        for pc, value in ((18, 49), (19, 2861 + 256), (20, 723509 + 65536)):
            bad = WORDS.copy()
            bad[pc] = value
            self.rejected(bad)

    def test_certificate_mutants_are_not_runtime_tests(self):
        for field in ('pcs', 'site_words', 'predecessors', 'words_sha256_le', 'external'):
            cert = copy.deepcopy(self.cert)
            cert[field] = []
            self.assertFalse(verify.verify(WORDS, cert))
        # Resume PC, poll, growth, identity and argc are obligations only;
        # false claims/removal are refused, but real VM mutants aren't modeled.
        for obligation in self.cert['external']:
            cert = copy.deepcopy(self.cert)
            cert['external'].remove(obligation)
            self.assertFalse(verify.verify(WORDS, cert))
        cert = copy.deepcopy(self.cert)
        cert['pcs'][3] = 22
        self.assertFalse(verify.verify(WORDS, cert))

    def test_deterministic_branch_fuzz(self):
        rng = random.Random(72193)
        for _ in range(5000):
            pc = rng.choice([x for x in range(len(WORDS)) if x not in (18, 19, 20)])
            dest = rng.choice((19, 20))
            bad = WORDS.copy()
            bad[pc] = rng.choice((jmp, branch))(pc, dest)
            self.rejected(bad)

    def test_word_binding(self):
        for pc in range(len(WORDS)):
            bad = WORDS.copy()
            bad[pc] ^= 256
            self.assertFalse(verify.verify(bad, self.cert))


if __name__ == '__main__':
    unittest.main()
