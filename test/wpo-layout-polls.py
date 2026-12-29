"""AI-authored regression for generated kernel and driver poll attribution."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bench"))
from wpo_layout import kernel_body, nested_polls


def executor(ident, body):
    return (f"static BenderNativeStep nx_{ident}(void) {{\n{body}\n}}\n"
            f"static const BenderNativeCode nx_{ident}_code = {{0}};\n").encode()


def poll(pc, optimized):
    if not optimized:
        return f"if (bender_native_poll(1)) NX_EXIT({pc},BENDER_NATIVE_INTERRUPT);\n"
    return ("if (bender_native_poll(1)) {\n"
            f"bender_native_set_pc(f, d->bytecode + {pc});\n"
            f"*pc = d->bytecode + {pc};\nreturn BENDER_NATIVE_INTERRUPT;\n}}\n")


class KernelPollTests(unittest.TestCase):
    def test_other_executors_do_not_contribute(self):
        driver = executor(10, poll(12, True) * 7)
        for optimized in (True, False):
            kernel = executor(1, poll(18, optimized) + poll(52, optimized))
            for source in (driver + kernel, kernel + driver):
                self.assertEqual(nested_polls(kernel_body(source, "1"), "1", optimized), [18, 52])

    def test_incomplete_and_ambiguous_evidence(self):
        body = poll(18, True) + poll(52, True)
        kernel = executor(1, body)
        for source in (kernel + kernel, executor(10, body), executor(1, poll(18, True)),
                       executor(1, poll(18, True) * 2), kernel.replace(b"*pc =", b"other ="),
                       kernel.replace(b"{\nbender_native_set_pc", b"{}\n{\nbender_native_set_pc", 1),
                       kernel.replace(b"*pc = d->bytecode + 52", b"*pc = d->bytecode + 51")):
            with self.assertRaises(RuntimeError):
                nested_polls(kernel_body(source, "1"), "1", True)


if __name__ == "__main__":
    unittest.main()
