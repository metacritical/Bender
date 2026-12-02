"""AI-authored opt-in matrix_statistics port; does not modify canonical sources."""

import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]


def replace_once(source: str, pattern: str, replacement: str) -> str:
    transformed, count = re.subn(pattern, replacement, source, flags=re.M)
    if count != 1:
        raise ValueError(f"expected a single match for {pattern!r}, found {count}")
    return transformed


def transform(source: str) -> str:
    """Replace the named product helpers and their matrix storage in perf.ben."""
    for name in ("matmul!", "gram!", "trace4", "mean", "randmatstat", "randmatmul"):
        if len(re.findall(rf"^\(defn {re.escape(name)}\s", source, re.M)) != 1:
            raise ValueError(f"expected one top-level definition of {name}")
    # Replace whole product helpers. The selected source may have row offsets.
    source = replace_once(
        source, r"^\(defn matmul!\s[\s\S]*?^\(defn gram!\s[\s\S]*?(?=^\(defn trace4\s)",
        (HERE / "small.ben").read_text() + "\n",
    )
    trace_start = source.index("(defn trace4 ")
    trace_end = source.index("(defn mean ", trace_start)
    trace = source[trace_start:trace_end]
    for v in ("g2", "g4"):
        trace = replace_once(
            trace, rf"(\(def {v} \(matmul! )\(array/new-filled \(\* n n\) 0\.0\)",
            r"\1(tvec/new :f64 (* n n))",
        )
    source = source[:trace_start] + trace + source[trace_end:]
    stat_start = source.index("(defn randmatstat ")
    stat_end = source.index("(defn randmatmul ", stat_start)
    stat = source[stat_start:stat_end]
    for name in ("P", "Q"):
        stat = replace_once(stat, rf"(\(def {name} )\(array/new-filled 100 0\.0\)",
                            r"\1(tvec/new :f64 100)")
    for count, name in ((400, "P"), (100, "Q")):
        stat = replace_once(stat, rf"\(gram! \(array/new-filled {count} 0\.0\)(?= {name} )",
                            f"(gram! (tvec/new :f64 {count})")
    return source[:stat_start] + stat + source[stat_end:]


def build_module(output: Path, cc: str = "cc", extra_cflags: str = "") -> None:
    """Build just the opt-in DSO, with no changes to the Bender runtime build."""
    if os.name != "posix":
        raise ValueError("the experiment's module build helper requires POSIX")
    shared = ["-bundle", "-undefined", "dynamic_lookup"] if sys.platform == "darwin" else ["-shared"]
    subprocess.run(
        [*shlex.split(cc), "-O3", "-std=c99", "-Wall", "-Wextra", "-fPIC", "-fvisibility=hidden",
         *shlex.split(extra_cflags), "-fno-fast-math", "-ffp-contract=off", *shared,
         "-Isrc/include", "-Isrc/conf", "-Isrc/core", HERE / "small.c",
         "-o", output.resolve()],
        cwd=REPO, check=True,
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-module", type=Path, required=True)
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    parser.add_argument("--cflags", default="")
    opts = parser.parse_args()
    build_module(opts.build_module, opts.cc, opts.cflags)
