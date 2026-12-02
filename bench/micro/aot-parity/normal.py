"""AI-authored independent opt-in bulk normal stream for perf.ben."""

import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]


def transform(source: str) -> str:
    """Replace only the top-level normal-fill helper; keep packing and RNG setup."""
    helper = (HERE / "normal-prep.ben").read_text()
    pattern = r"(?m)^\(defn fill-randn! \[a rng st\]\n(?:[ \t]+[^\n]*\n)+(?=\n|\Z)"
    result, count = re.subn(pattern, lambda _: helper, source)
    if count != 1:
        raise ValueError(f"expected one canonical fill-randn! helper, found {count}")
    return result


def build_module(output: Path, cc: str = "cc", extra_cflags: str = "") -> None:
    if os.name != "posix":
        raise ValueError("the module build helper requires POSIX")
    shared = ["-bundle", "-undefined", "dynamic_lookup"] if sys.platform == "darwin" else ["-shared"]
    subprocess.run(
        [*shlex.split(cc), "-O3", "-std=c99", "-Wall", "-Wextra", "-fPIC", "-fvisibility=hidden",
         *shlex.split(extra_cflags), "-fno-fast-math", "-ffp-contract=off", *shared,
         "-Isrc/include", "-Isrc/conf", HERE / "normal.c", "-lm", "-o", output.resolve()],
        cwd=REPO, check=True,
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    operation = parser.add_subparsers(dest="action", required=True)
    build = operation.add_parser("build", help="build the optional native module")
    build.add_argument("output", type=Path)
    build.add_argument("--cc", default=os.environ.get("CC", "cc"))
    build.add_argument("--cflags", default="")
    rewrite = operation.add_parser("transform", help="write an opted-in copy of perf.ben")
    rewrite.add_argument("source", type=Path)
    rewrite.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.action == "build":
        build_module(args.output, args.cc, args.cflags)
    else:
        if args.source.resolve() == args.output.resolve():
            parser.error("choose an output distinct from the input source")
        args.output.write_text(transform(args.source.read_text()))


if __name__ == "__main__":
    main()
