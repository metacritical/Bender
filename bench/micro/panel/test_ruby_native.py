"""AI-authored checks for benchmark receipt validation and publication."""
import unittest

import ruby_native


def arm():
    samples = {
        row: [{"block": i, "rc": 0, "stdout": output, "ms": 1.0} for i in range(3)]
        for row, (_, output) in ruby_native.CASES.items()
    }
    return {"samples": samples, "warmups": {row: runs[0].copy() for row, runs in samples.items()},
            "status": "verified", "builds": {}, "failures": {}}


class RubyNative(unittest.TestCase):
    def setUp(self):
        self.receipt = {"blocks": 3, "smoke": False, "arms": {
            "bender-aot-native": arm(), "natalie": arm(), "clojurenative": arm(),
        }}

    def test_one_complete_compiler_is_enough(self):
        arms = self.receipt["arms"]
        arms["clojurenative"]["samples"]["fib-12"][1]["rc"] = -10
        self.assertTrue(ruby_native.publishable(self.receipt))
        self.assertNotIn("clojurenative", ruby_native.verified_samples(self.receipt)["fib-12"])
        del arms["natalie"]
        self.assertFalse(ruby_native.publishable(self.receipt))

    def test_rejects_wrong_output_bad_preflight_and_duplicate_block(self):
        arms = self.receipt["arms"]
        arms["natalie"]["samples"]["primes-12"][0]["stdout"] = "148932\n"
        arms["natalie"]["samples"]["hello"][2]["block"] = 1
        arms["clojurenative"]["warmups"]["fib-1"]["stdout"] = "19968960"
        rows = ruby_native.verified_samples(self.receipt)
        self.assertNotIn("natalie", rows["primes-12"])
        self.assertNotIn("natalie", rows["hello"])
        self.assertNotIn("clojurenative", rows["fib-1"])
        self.assertFalse(ruby_native.publishable(self.receipt))

    def test_regular_peers_and_optional_strict_check(self):
        self.receipt["smoke"] = True
        self.assertFalse(ruby_native.publishable(self.receipt))
        self.assertIn("no timings for publication", ruby_native.render(self.receipt))
        self.receipt.update(smoke=False, arms={"bender-interp": arm(), "cruby-yjit": arm()})
        self.assertTrue(ruby_native.publishable(self.receipt))
        self.assertFalse(ruby_native.publishable(self.receipt, require_native_peer=True))
        self.assertNotIn("Natalie blog", ruby_native.render(self.receipt))


if __name__ == "__main__":
    unittest.main()
