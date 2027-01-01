"""Compare guarded captured integers with the original production generator.

Apple Silicon, Apple Clang, LLDB and SBCL. Whole processes include startup
and writing the same file. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from pathlib import Path
import re
from statistics import median
import subprocess
from time import perf_counter_ns
from unittest.mock import patch

import applications as app
from application_shapes import disassemble, text_symbols

SOURCE = app.GAME / "fasta.ben"
SWITCH = "BENDER_WPO_STATE_U32"
LITERALS = "BENDER_WPO_STATE_LITERALS"
SIZE = 700000


def inspect(folder, mode, enabled, literals=False):
    """Stop inside the actual arithmetic, outside any timing sample."""
    names = (folder / f"{mode}-native/native-executors.txt").read_text().splitlines()
    ident, = [s.split()[0] for s in names if s.split()[1] == "gen-random"]
    symbol = f"nx_{ident}"
    text = (folder / f"{mode}-linked.log").read_text()
    match = re.search(rf"^([a-f0-9]+) <_{symbol}>:\n(.*?)(?:\n\n|\Z)", text, re.M | re.S)
    if not match:
        raise ValueError(f"no linked generator in {folder}")
    base, body = match.groups()
    # A linked multiply/subtract is the actual constant-remainder path.
    # Check the instruction independently of the C source and disallow a
    # remaining variable integer divisor. AI-authored by OpenAI GPT-6.3 Astra.
    if literals:
        generated = (folder / f"{mode}-native/native.c").read_text()
        if "wpos_u32_4 % 139968u" not in generated or re.search(r"\b[su]div\b", body):
            raise ValueError(f"constant divisor not lowered: {folder}")
    op = "msub" if literals else "udiv" if enabled else "fmul"
    hit = re.search(rf"^([a-f0-9]+):\s+{op}\s+{'[wx]' if enabled else 'd'}", body, re.M)
    if not hit or not re.search(r"\bfdiv\b", body):
        raise ValueError(f"unexpected generator arithmetic: {folder}")
    offset = int(hit[1], 16) - int(base, 16)
    log = app.capture(folder, "hot", ["lldb", "--batch", "--no-lldbinit",
        "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
        "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false",
        "-o", f"breakpoint set -n {symbol} -K false -R {offset:#x}",
        "-o", "process launch -i /dev/null -o /dev/null -- 1000",
        "-o", "breakpoint list 1", folder / mode])
    if ("stop reason = breakpoint 1.1" not in log or "resolved = 1, hit count = 1" not in log
            or not re.search(rf"^->.*<\+{offset}>:\s+{op}\s", log, re.M)):
        raise ValueError(f"no {op} hit in {symbol}")
    return dict(symbol=symbol, offset=offset, operation=op,
                bytes=4 * len(re.findall(r"^[a-f0-9]+:", body, re.M)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--literals", action="store_true", help="compare guarded captured literals against dynamic uint32")
    args = parser.parse_args()
    out = args.out.resolve()
    if app.ROOT == out or app.ROOT in out.parents:
        parser.error("use a new evidence directory outside the checkout")
    out.mkdir(parents=True)
    app.ENV.update(BENDER_NUM_THREADS="1", BENDER_JIT="off", XDG_CACHE_HOME=str(out / "cache"))
    version = app.capture(out, "version", [app.BENDER, "-v"]).strip()
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=app.ROOT, text=True).strip()
    if revision[:9] not in version:
        raise ValueError("rebuild the current Bender revision")
    oracle = app.module("fasta_reference", app.GAME / "game_fasta_reference.py")
    digest = oracle.checked_digest(SIZE, oracle.render(SIZE))
    peer = app.GAME / "sbcl-best/fasta.lisp"
    c = app.GAME / "ports/c/fasta.c"
    report = dict(revision=revision, version=version, size=SIZE, expected_sha256=digest,
                  source_sha256=app.sha(SOURCE), definitions=app.bytecode(out, SOURCE),
                  sbcl=app.lisp(out, "sbcl", peer, []), clang_source_sha256=app.sha(c),
                  builds={}, blocks=[], scope="whole-process ms, production WPO, no PGO or JIT")
    exe = out / "clang"
    app.run(out, "clang-build", ["/usr/bin/clang", c, "-std=c11", "-O3", "-ffp-contract=off",
                                 "-fno-fast-math", "-lm", "-o", exe])
    symbols = text_symbols(app.capture, out, exe, "clang")
    disassemble(app.capture, out, exe, "clang", [s for s in ("main", "randomseq") if s in symbols])
    commands = {"clang": [exe, str(SIZE)],
                "sbcl": [*app.SBCL, "--load", out / "sbcl.fasl", "--eval", f"(game-main {SIZE})"],
                "vm": [app.BENDER, "--no-jit", SOURCE, str(SIZE)]}
    for mode in ("c", "direct"):
        for enabled in (False, True):
            integer = args.literals or enabled
            literals = args.literals and enabled
            label = mode + ("-literal" if literals else "-u32" if integer else "")
            folder = out / label
            folder.mkdir()
            # Keep the measured arithmetic in the generator even after
            # production enables inlining. AI-authored by OpenAI GPT-6.3 Astra.
            options = {SWITCH: str(int(integer)), LITERALS: str(int(literals)), "BENDER_WPO_STATE_CALL": "0"}
            with patch.dict(app.ENV, options):
                build = app.aot(folder, SOURCE, mode)
            build.update(options=options, generator=inspect(folder, mode, integer, literals))
            report["builds"][label] = build
            commands[label] = [folder / mode, str(SIZE)]
    report["commands"] = {key: list(map(str, val)) for key, val in commands.items()}
    labels = list(commands)
    # Each arm visits every position twice, in opposite carryover directions.
    orders = [[labels[(i + j) % 7] for j in (0, 1, 6, 2, 5, 3, 4)][::d]
              for d in (1, -1) for i in range(7)]
    output = out / "stdout"
    for i, order in enumerate([labels, *orders]):
        times, hashes = {}, {}
        for label in order:
            with output.open("wb") as stream:
                start = perf_counter_ns()
                process = subprocess.run(commands[label], env=app.ENV, cwd=out, stdin=subprocess.DEVNULL,
                                         stdout=stream, stderr=subprocess.PIPE, check=True, timeout=90)
                times[label] = (perf_counter_ns() - start) / 1e6
            hashes[label] = app.sha(output)
            if process.stderr or hashes[label] != digest:
                raise ValueError((label, i, hashes[label], process.stderr[:500]))
        row = dict(order=order, ms=times, sha256=hashes)
        if i:
            report["blocks"].append(row)
        else:
            report["warmup"] = row
        app.write_json(out / "results.json", report)
    report["medians"] = {key: median(b["ms"][key] for b in report["blocks"]) for key in labels}
    app.write_json(out / "results.json", report)
    print(report["medians"])


if __name__ == "__main__":
    main()
