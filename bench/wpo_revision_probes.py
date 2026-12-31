"""Check the two production paths separately, outside every timing run.

Supply the clean compiler checkout and a completed revision pair directory.
The probe and opt-out must reproduce their respective native C hashes.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from itertools import permutations
import json
import os
from pathlib import Path
import re
import shutil

import wpo_game_progress as game
from wpo_revision_pair import checkout, compile_arm
from wpo_c_paired import execute


CASES = {
    "fannkuch": ("I32_WRITERS", "UNBOXED", rb"wpo-unboxed i32=(\d+)", 1),
    "k-nucleotide": ("TABLE_HIT", "TABLE_HIT", rb"wpo-table-hit commits=(\d+)", 2),
}


def backedges(size):
    """Count loop backedges independently of the benchmark's rotation order."""
    total = over = maximum = 0
    for perm in permutations(range(size)):
        cells = list(perm)
        steps = size  # Initial copy.
        while cells[0]:
            width = cells[0] + 1
            steps += 1 + width // 2  # One flip and one backedge per swap.
            cells[:width] = cells[width - 1::-1]
        total += 1
        over += steps > 128
        maximum = max(maximum, steps)
    return total, over, maximum


def counts(name, log):
    pattern, sites = CASES[name][2:]
    values = []
    for line in log.splitlines():
        if name == "fannkuch" and re.fullmatch(rb"wpo-unboxed (write=\d+|length=\d+|boxed=\d+ strip=\d+)", line):
            continue
        match = re.fullmatch(pattern, line)
        game.require(match, f"{name}: unexpected probe output: {line!r}")
        values.append(int(match[1]))
    game.require(len(values) <= sites, f"{name}: too many counter lines")
    return sum(values)


def check(root, panel, out):
    data = json.loads((panel / "results.json").read_text(encoding="utf-8"))
    game.require(data["status"] == "complete" and data["full_parity"], "need --full-parity")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    cc = shutil.which(env.get("CC", "clang"))
    game.require(cc, "C compiler required")
    env.update(LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
               CC=cc, WPO_REAL_CC=cc)
    tool = checkout(root, env)
    game.require(tool == data["tools"]["wpo"], "compiler changed since timing")
    out.mkdir(parents=True)
    game.require(game.write_verified_stdin(out / "input.fa") == data["stdin"], "changed input")
    report = dict(tool=tool, cases={})
    for name, (switch, probe, _, _) in CASES.items():
        work = out / name
        work.mkdir()
        case = data["cases"][name]
        game.require(case["stdout"] == game.expected(name) and case["sources"] == game.sources(name),
                     f"{name}: different workload")
        wrapper = work / "cc"
        wrapper.write_text(f'#!/bin/sh\nexec "$WPO_REAL_CC" -DBENDER_WPO_{probe}_PROBE "$@"\n')
        wrapper.chmod(0o700)
        enabled = compile_arm(work, name, root, "probe", dict(env, CC=str(wrapper)))
        disabled = compile_arm(work, name, root, "disabled", env, {"BENDER_WPO_" + switch: "0"})
        for build, arm in ((enabled, "wpo"), (disabled, "before")):
            game.require(build["generated"] == case["builds"][arm]["generated"],
                         f"{name}: {arm} source mismatch")
            game.require(not build["permutation"], "unexpected fixed template")
        results = {}
        for small, size in ((True, "small"), (False, "performance")):
            execute(out, name, "disabled", env, small)
            logs = []
            for forced in ("0", "1"):
                execute(out, name, "probe", dict(env, BENDER_NATIVE_FORCE_DEOPT=forced),
                        small, diagnostics=logs)
            normal, forced = (counts(name, log) for log in logs)
            game.require(normal > 0 and forced == 0, f"{name}/{size}: expected commits and recovery")
            if name == "fannkuch":
                total, over, maximum = backedges(7 if small else game.CASES[name])
                # Other guards may also decline on a different host.
                # AI-authored by OpenAI GPT-6.3 Astra.
                game.require(normal <= total - over, f"{name}/{size}: exceeded backedge limit")
                print(name, size, f"permutations={total} above_limit={over} maximum={maximum}")
            results[size] = dict(commits=normal, forced=forced, stderr=[s.decode() for s in logs])
            print(name, size, normal, forced)
        report["cases"][name] = dict(probe=enabled, disabled=disabled, results=results)
    (out / "probes.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("root", "panel", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    check(args.root.resolve(), args.panel.resolve(), args.out.resolve())
