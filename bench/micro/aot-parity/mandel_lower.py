"""AI-authored fail-closed post-emit lowering for one proved AOT executor."""

import hashlib
from pathlib import Path
import re
from typing import NamedTuple

BODY = Path(__file__).resolve().with_name("mandel-register.inc")
WORDS = (539, 66331, 1067, 1342440740, 1180958, 33687050, 50530058, 117835782,
         67634722, 132638, 3100, 33687050, 50530058, 117835784, 525830, 133163,
         34080522, 50792202, 17236742, 393755, 17040389, 4294962716, 1027)
EXACT_EXECUTOR = "56fa239a0a5c378da81683667241bab517e310c31bab0ba7e1ee63d673a795d2"
# The panel's TVEC-on emission adds only an #undef NX_TVEC_PUT at the end.
TVEC_EXECUTOR = "158a93297d2c280bf35fb0a05359a14a0faadadc28c2acb85f5b3c1691719fac"
PRELUDE = "0b2b148de63d17ad51d0e5b96b27990ac44211e0e5795d7abf3d80ee0fd8608f"
FLOAT_HEADER = "#include <float.h>\n"
ATTESTATION = """#include <stdio.h>
static unsigned witness_entries;
#define MANDEL_WITNESS_ENTER() (++witness_entries)
__attribute__((destructor)) static void report_witness(void) {
    fprintf(stderr, "mandel-witness-hits=%u\\n", witness_entries);
}
"""


def digest(text):
    return hashlib.sha256(text.encode()).hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


class Shape(NamedTuple):
    tag: str
    prelude: str
    executor: str
    start: int
    stop: int
    executor_sha256: str

    def rename(self, text, tag):
        return re.sub(rf"\b{self.tag}(?=\b|_)", tag, text)

    def metadata(self):
        return dict(tag=self.tag, prelude_sha256=PRELUDE, executor_sha256=self.executor_sha256)


def match(native):
    words = ",".join(map(str, WORDS))
    hits = re.findall(rf"^static const uint32_t (nx_\d+)_words\[\] = \{{{words}\}};$",
                      native, re.M)
    require(len(hits) == 1, f"expected one exact Mandelbrot instruction array, got {hits}")
    tag, = hits
    prelude = native.split("static int nx_s4_pure_cfun(", 1)[0]
    require(digest(prelude) == PRELUDE, "unexpected native C prelude; review boxing/FP lowering")
    start = native.index(f"static BENDER_THREAD_LOCAL uint64_t {tag}_entries,")
    stop = native.index(";\n", native.index(f"static const BenderNativeCode {tag}_code = ", start)) + 2
    executor = native[start:stop]
    normalized = re.sub(rf"\b{tag}(?=\b|_)", "nx_shape", executor)
    executor_sha256 = digest(normalized)
    require(executor_sha256 in (EXACT_EXECUTOR, TVEC_EXECUTOR),
            "exact executor/descriptor shape changed; review before changing the lowering")
    lazy = f"case {tag.removeprefix('nx_')}: ok = bender_native_register(f, &{tag}_code); break;"
    require(native.count(f"\n    bender_native_registry_add(&{tag}_code);\n") == 1
            and native.count(f"\n{lazy}\n") == 1,
            "expected both original descriptor registration paths exactly once")
    return Shape(tag, prelude, executor, start, stop, executor_sha256)


def insert_scalar(executor):
    # match() has already pinned the entire executor, including the PC switch.
    return executor.replace("L0:;\n", "L0:;\n" + BODY.read_text(), 1)


def scoped_executor(shape, promote):
    """The panel disables telemetry *only* in this executor, in every arm.

    Both control and promoted paths use the existing panel FP flags. Other
    native functions still report work to the telemetry-enabled launcher.
    """
    executor = shape.executor
    begin = ('#pragma push_macro("BENDER_NATIVE_TELEMETRY")\n'
             '#undef BENDER_NATIVE_TELEMETRY\n#define BENDER_NATIVE_TELEMETRY 0\n')
    end = '#pragma pop_macro("BENDER_NATIVE_TELEMETRY")\n'
    if promote:
        begin += ('#if !defined(__apple_build_version__) || !defined(__aarch64__)\n'
                  '#error The Mandelbrot panel requires Apple Clang arm64\n#endif\n'
                  '#define MANDEL_WITNESS_OPT_IN\n#define MANDEL_WITNESS_REQUIRE\n')
        end = "#undef MANDEL_WITNESS_REQUIRE\n#undef MANDEL_WITNESS_OPT_IN\n" + end
        executor = insert_scalar(executor)
    return begin + executor + end


def lower(native, *, promote):
    shape = match(native)
    return shape, (FLOAT_HEADER + native[:shape.start] + scoped_executor(shape, promote)
                   + native[shape.stop:])


def differential_source(shape):
    return (FLOAT_HEADER + shape.prelude +
            shape.rename(scoped_executor(shape, False), "nx_original") +
            shape.rename(scoped_executor(shape, True), "nx_candidate"))
