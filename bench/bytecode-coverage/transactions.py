"""Measure captured calls and retained arrays with separate linked-code witnesses.

Apple Silicon, Clang, LLDB and SBCL. Run bench-bytecode-transactions with
a fresh external --out directory. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from hashlib import sha256
from itertools import permutations
from pathlib import Path
import re
from statistics import median
import subprocess
from time import perf_counter_ns
from unittest.mock import patch

import applications as app


def options(names, value="1"):
    return {"BENDER_WPO_" + key: value for key in names.split()}


ARRAYS = options("I32_EXACT I32_ENTRY I32_FORWARD I32_RETAIN")
CELLS = options("I32_PACKED_BANKS I32_ROTATION_TRACES I32_LOOKAHEAD", "0")
CASES = {
    "fasta": ((700000, 360001), {"prefix": options("STATE_U32", "0"),
                                  "pair": options("STATE_REPEAT", "0"), "production": {}}),
    "fannkuch": ((10, 9), {
        "plain": {**CELLS, **options("I32_RETAIN I32_BOUNDS I32_FORWARD", "0")},
        "retained": {**CELLS, **ARRAYS, **options("I32_BOUNDS", "0")},
        "bounds": {**CELLS, **ARRAYS, **options("I32_BOUNDS")},
        "production": {},
    }),
}


def confirmed_offset(text, label, op, candidates):
    """Tie the actual stop to its resolved breakpoint and disassembly."""
    symbol = re.escape(label)
    for number, offset in enumerate(candidates, 1):
        if not re.search(rf"stop reason = breakpoint {number}\.1\s*$", text, re.M):
            continue
        if not re.search(rf"^{number}: name = '{symbol}', locations = 1, resolved = 1, hit count = 1\s*$",
                         text, re.M):
            break
        instruction = r"\S+" if op == "entry" else re.escape(op)
        if re.search(rf"^c`{symbol}:\n->\s+0x[a-f0-9]+ <\+{offset}>:\s+{instruction}(?:\s|$)", text, re.M):
            return offset
    raise ValueError((label, op, "unconfirmed execution"))


def check_body(folder, name, mode):
    """Stop in the timed binary at the actual operation, before measuring."""
    code = (folder / "c-native/native.c").read_text()
    label = None
    if name == "fasta":
        repeated = mode in ("production", "boxed", "carried")
        for marker, enabled in (("nx_state_chain_", mode != "prefix"),
                                ("next = nx_state_repeat_", repeated),
                                ("nx_chain_consume_", mode in ("production", "carried")),
                                ("++counter_4;", mode == "production")):
            if (marker in code) != enabled:
                raise ValueError((mode, marker))
        if repeated:
            label, = re.findall(r"next = (nx_state_repeat_\d+_\d+)\(", code)
    else:
        if ("next = nx_retain_" in code) != (mode != "plain"):
            raise ValueError((mode, "retained writer"))
        if ("int32_t idx_" in code) != (mode in ("bounds", "production")):
            raise ValueError((mode, "index propagation"))
        for marker in ("Retained packed banks:", "Composed rotation paths:", "Independent packed writers:"):
            if (marker in code) != (mode == "production"):
                raise ValueError((mode, marker))
        if mode != "plain":
            label, = re.findall(r"next = (nx_retain_\d+_\d+)\(", code)
    if not label:
        return None
    asm = (folder / "c-linked.log").read_text()
    base, body = re.findall(rf"^([a-f0-9]+) <_{label}>:\n(.*?)(?:\n\n|\Z)", asm, re.M | re.S)[0]
    sites = {"entry": [0]}
    if name == "fasta":
        if re.search(r"\b[su]div\b", body):
            raise ValueError("unexpected variable integer division")
        # Clang may duplicate the arithmetic on different control-flow paths.
        # Stop at the first executed copy, regardless of its layout in memory.
        # AI-authored by OpenAI GPT-6.3 Astra.
        sites = {op: [int(addr, 16) - int(base, 16)
                      for addr in re.findall(rf"^([a-f0-9]+):\s+{op}\s", body, re.M)]
                 for op in ("msub", "fdiv")}
    size = "1000" if name == "fasta" else "7"
    offsets = {}
    for op, candidates in sites.items():
        if not candidates:
            raise ValueError((label, op, "missing instruction"))
        breaks = []
        for offset in candidates:
            breaks.extend(["-o", f"breakpoint set -n {label} -K false -R {offset:#x}"])
        text = app.capture(folder, "hit-" + op, ["lldb", "--batch", "--no-lldbinit",
            "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
            "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false",
            *breaks,
            "-o", f"process launch -i /dev/null -o /dev/null -- {size}",
            "-o", "breakpoint list", folder / "c"])
        offsets[op] = confirmed_offset(text, label, op, candidates)
    return dict(symbol=label, offsets=offsets, candidates=sites)


def launch(exe, size, expected, force=False):
    env = dict(app.ENV)
    if force:
        env["BENDER_NATIVE_FORCE_DEOPT"] = "1"
    start = perf_counter_ns()
    p = subprocess.run([exe, str(size)], cwd=exe.parent, env=env,
                       stdin=subprocess.DEVNULL, capture_output=True, timeout=90, check=True)
    elapsed = perf_counter_ns() - start
    digest = sha256(p.stdout).hexdigest()
    if p.stderr or digest != expected:
        raise ValueError((exe, size, digest, p.stderr[:200]))
    return dict(ns=elapsed, sha256=digest)


def run(folder, name, sizes, variants):
    folder.mkdir()
    src = app.GAME / (name + ".ben")
    peer = app.GAME / "sbcl-best" / (name + ".lisp")
    evidence = dict(source=app.sha(src), definitions=app.bytecode(folder, src),
                    sbcl=app.lisp(folder, "sbcl", peer, []), builds={}, timings={})
    if name == "fasta":
        ref = app.module("fasta_oracle", app.GAME / "game_fasta_reference.py")
        expected = {n: sha256(ref.render(n)).hexdigest() for n in sizes}
        small = 1000
    else:
        ref = app.module("flip_oracle", app.GAME / "game_fannkuch_reference.py")
        expected = {10: app.sha(app.GAME / "expected/perf/fannkuch.10.out"),
                    9: sha256(ref.witness(9)[0]).hexdigest()}
        small = 7
    for mode, settings in variants.items():
        dst = folder / mode
        dst.mkdir()
        with patch.dict(app.ENV, settings):
            build = app.aot(dst, src, "c")
        build.update(options=settings, linked=check_body(dst, name, mode))
        build["forced"] = launch(dst / "c", small, app.sha(app.GAME / f"expected/{name}.{small}.out"), True)
        evidence["builds"][mode] = build
    for n in sizes:
        def block(order):
            return {mode: launch(folder / mode / "c", n, expected[n]) for mode in order}
        warm = block(variants)
        cycles = 6 if len(variants) == 2 else 1
        rows = [block(order) for _ in range(cycles) for order in permutations(variants)]
        ms = {mode: median(row[mode]["ns"] for row in rows) / 1e6 for mode in variants}
        evidence["timings"][n] = dict(warmup=warm, rounds=rows, median_ms=ms)
        print(name, n, ms, flush=True)
    return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--carry", action="store_true", help="compare boxed and carried FASTA batches")
    group.add_argument("--counters", action="store_true", help="isolate uint32 FASTA caller counters")
    args = parser.parse_args()
    out = args.out.resolve()
    if out == app.ROOT or app.ROOT in out.parents:
        parser.error("choose a new directory outside the checkout")
    out.mkdir(parents=True)
    app.ENV.update(BENDER_NUM_THREADS="1", BENDER_JIT="off", XDG_CACHE_HOME=str(out / "cache"))
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=app.ROOT, text=True).strip()
    if rev[:9] not in app.capture(out, "version", [app.BENDER, "-v"]):
        raise ValueError("clean and rebuild the current revision")
    report = dict(revision=rev, compiler=app.sha(app.BENDER), runner=app.sha(Path(__file__)),
                  scope="whole processes, generated C, production WPO, no JIT or PGO")
    cases = CASES
    if args.carry or args.counters:
        carried = options("STATE_COUNTERS", "0")
        variants = ({"boxed": options("STATE_CARRY STATE_COUNTERS", "0"), "carried": carried}
                    if args.carry else {"carried": carried, "production": {}})
        cases = {"fasta": (CASES["fasta"][0], variants)}
    for name, (sizes, variants) in cases.items():
        report[name] = run(out / name, name, sizes, variants)
        app.write_json(out / "results.json", report)


if __name__ == "__main__":
    main()
