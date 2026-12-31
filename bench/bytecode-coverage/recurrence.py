"""Compare integer range widening at the original 100-million-step input.

Apple Silicon with LLDB, Apple Clang and SBCL. Time complete processes
including startup and output. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
import json
from pathlib import Path
import re
from statistics import median
import subprocess
from time import perf_counter_ns
from unittest.mock import patch

import applications as app
from application_shapes import disassemble

SWITCH = "BENDER_WPO_NONNEGATIVE_RANGES"
UNSIGNED = "BENDER_WPO_UNSIGNED_REM"
SOURCE = app.BENCH / "runtime-m2/cpu.ben"
PEER = app.HERE / "numeric-peers.lisp"
SIZE = "100000000"


def inspect(folder, mode, operation):
    """A breakpoint in the actual division sequence excludes a generic fallback."""
    text = (folder / f"{mode}-linked.log").read_text()
    match = re.search(r"^([a-f0-9]+) <_(nxls_nx_\d+_\d+)>:\n(.*?)(?:\n\n|\Z)", text, re.M | re.S)
    if not match:
        raise ValueError("missing specialized loop")
    address, symbol, body = match.groups()
    instruction = re.search(rf"^([a-f0-9]+):\s+({operation})\s+", body, re.M)
    if not instruction or (operation != "sdiv" and re.search(r"\b[us]div\b", body)):
        raise ValueError(f"unexpected division sequence in {symbol}")
    offset = int(instruction[1], 16) - int(address, 16)
    log = app.capture(folder, "hot", ["lldb", "--batch", "--no-lldbinit",
        "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
        "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false",
        "-o", f"breakpoint set -n {symbol} -K false -R {offset:#x}",
        "-o", "process launch -i /dev/null -o /dev/null", "-o", "breakpoint list 1", folder / mode])
    if ("stop reason = breakpoint 1.1" not in log or "resolved = 1, hit count = 1" not in log
            or not re.search(rf"^->.*<\+{offset}>:\s+{instruction[2]}\s", log, re.M)):
        raise ValueError(f"no {instruction[2]} hit in {symbol}")
    return dict(symbol=symbol, offset=offset, operation=instruction[2],
                bytes=4 * len(re.findall(r"^[a-f0-9]+:", body, re.M)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    out = parser.parse_args().out.resolve()
    out.mkdir(parents=True)
    app.ENV.update(BENDER_NUM_THREADS="1", BENDER_JIT="off", XDG_CACHE_HOME=str(out / "cache"))
    version = app.capture(out, "version", [app.BENDER, "-v"]).strip()
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=app.ROOT, text=True).strip()
    if revision[:9] not in version:
        raise ValueError("rebuild the current Bender revision")
    report = dict(version=version, revision=revision, iterations=int(SIZE),
                  peers={p.name: app.sha(p) for p in (PEER, PEER.with_suffix(".c"))},
                  source_sha256=app.sha(SOURCE), definitions=app.bytecode(out, SOURCE),
                  builds={}, blocks=[], scope="whole-process milliseconds; production WPO; no JIT or PGO")
    native = out / "clang"
    app.run(out, "clang-build", ["clang", "-O3", "-ffp-contract=off", "-fno-fast-math",
                                PEER.with_suffix(".c"), "-o", native])
    disassemble(app.capture, out, native, "clang", ["cpu_run"])
    fasl = out / "cpu.fasl"
    app.run(out, "sbcl-build", [*app.SBCL, "--eval",
            f'(assert (not (nth-value 2 (compile-file {json.dumps(str(PEER))} '
            f':output-file {json.dumps(str(fasl))}))))'])
    lisp = [*app.SBCL, "--load", fasl]
    listing = app.capture(out, "sbcl", [*lisp, "--eval", "(disassemble #'cpu-run)"])
    if "; disassembly for CPU-RUN" not in listing:
        raise ValueError("missing SBCL recurrence")
    commands = {"clang": [native, "cpu", SIZE], "sbcl": [*lisp, "--eval", f"(princ (cpu-run {SIZE}))"],
                "vm": [app.BENDER, "--no-jit", SOURCE]}
    for mode in ("c", "direct"):
        for suffix, operation in (("", "sdiv"), ("-range", "smulh"), ("-unsigned", "umulh")):
            label = mode + suffix
            folder = out / label
            folder.mkdir()
            options = {SWITCH: "1" if suffix else "0", UNSIGNED: "1" if suffix == "-unsigned" else "0"}
            with patch.dict(app.ENV, options):
                build = app.aot(folder, SOURCE, mode)
            commands[label] = [folder / mode]
            build["options"] = options
            build["hot"] = inspect(folder, mode, operation)
            report["builds"][label] = build
    # Odd-size balanced orders: each position twice and both carryover directions.
    labels = list(commands)
    if len(labels) != 9:
        raise ValueError("update the balanced schedule")
    orders = [[labels[(i + j) % 9] for j in (0, 1, 8, 2, 7, 3, 6, 4, 5)][::d]
              for d in (1, -1) for i in range(9)]
    for i, order in enumerate([labels, *orders]):
        times = {}
        for label in order:
            start = perf_counter_ns()
            result = subprocess.check_output(commands[label], cwd=out, env=app.ENV,
                                             stdin=subprocess.DEVNULL, timeout=60)
            times[label] = (perf_counter_ns() - start) / 1e6
            (out / f"{i}-{label}.out").write_bytes(result)
            values = result.split()
            if len(values) != (1 if label in ("clang", "sbcl") else 2) or values[-1] != b"1209575029":
                raise ValueError((label, i, result))
        if i:
            report["blocks"].append(dict(order=order, ms=times))
        else:
            report["warmup"] = times
        app.write_json(out / "results.json", report)
    report["medians"] = {label: median(row["ms"][label] for row in report["blocks"]) for label in labels}
    app.write_json(out / "results.json", report)
    print(report["medians"])


if __name__ == "__main__":
    main()
