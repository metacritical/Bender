"""Time production Bender, C and Spinel on the same nine Game inputs.

Check small VM and forced-recovery outputs before measuring fresh processes.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from hashlib import sha256
from itertools import permutations
import json
import os
from pathlib import Path
import platform
import shutil
from statistics import geometric_mean, median
import subprocess
from time import perf_counter_ns

import wpo_game_progress as game
from wpo_spinel_progress import MUTABLE_PORTS, SMALL_ORACLES


ARMS = ("wpo", "c", "spinel")


def build(out, name, env, spinel):
    work = out / name
    work.mkdir()
    sources = game.sources(name)
    ruby = game.GAME / f"ports/ruby/{name}.rb"
    sources[ruby.name] = game.digest(ruby)
    data = ruby.read_bytes()
    if name in MUTABLE_PORTS:
        assignment = b'line = ""' if name == "fasta" else b'bases = ""'
        game.require(assignment in data, f"{name}: expected mutable Ruby string")
        data = data.replace(assignment, assignment.replace(b'""', b"String.new"))
    (work / ruby.name).write_bytes(data)
    subprocess.run([spinel, ruby.name, "-o", "spinel"], cwd=work, env=env,
                   check=True, timeout=300)
    builds = {a: game.build(work, name, a, env) for a in ("wpo", "c")}
    native = (work / "wpo-native/native.c").read_bytes()
    game.require(b"nxir_exec_" not in native, "fixed permutation experiment enabled")
    return dict(sources=sources, ruby_compiled=sha256(data).hexdigest(),
                binaries={**{a: b["binary"] for a, b in builds.items()},
                          "spinel": game.digest(work / "spinel")},
                generated=builds["wpo"]["generated"], blocks=[])


def execute(out, name, arm, env, small):
    oracle = SMALL_ORACLES[name]
    fixtures = game.GAME / "expected"
    size = game.CASES[name]
    if small and size:
        size = int(oracle.split(".")[1])
    stdin = fixtures / "input.1000.fa" if small else out / "input.fa"
    expected = game.digest(fixtures / f"{oracle}.out") if small else game.expected(name)
    work = out / name
    cmd = [work / arm]
    if arm == "vm":
        cmd = [game.BENDER, "--no-jit", game.GAME / f"{name}.ben"]
    elif arm == "forced":
        cmd = [work / "wpo"]
        env = dict(env, BENDER_NATIVE_FORCE_DEOPT="1")
    if size:
        cmd.append(str(size))
    with (Path(os.devnull) if size else stdin).open("rb") as stream:
        start = perf_counter_ns()
        proc = subprocess.run(cmd, env=env, cwd=work, stdin=stream,
                              capture_output=True, timeout=600, check=True)
        elapsed = perf_counter_ns() - start
    game.require(sha256(proc.stdout).hexdigest() == expected,
                 f"{name}/{arm}: stdout mismatch (small={small})")
    return elapsed


def permutation_control(out, env):
    """Isolate the fixed bytecode idiom; never mix it into the nine-input panel."""
    work = out / "fannkuch"
    cmd = game.command(game.ROOT, env["CC"], "fannkuch", "wpo")
    cmd[-1] = "pattern"
    with (work / "pattern.log").open("xb") as log:
        subprocess.run(cmd, cwd=work, env=dict(env, BENDER_WPO_I32_PERMUTATION="1"),
                       stdout=log, stderr=subprocess.STDOUT, check=True, timeout=300)
    code = work / "pattern-native/native.c"
    game.require(b"nxir_exec_" in code.read_bytes(), "permutation helper was not emitted")
    execute(out, "fannkuch", "pattern", env, True)
    execute(out, "fannkuch", "pattern", dict(env, BENDER_NATIVE_FORCE_DEOPT="1"), True)
    order = ("wpo", "pattern")
    blocks = [{a: execute(out, "fannkuch", a, env, False) for a in sequence}
              for sequence in [order, *([order, order[::-1]] * 3)]]
    return dict(binary=game.digest(work / "pattern"), generated=game.digest(code),
                ns=blocks, median_ms={a: median(b[a] for b in blocks[1:]) / 1e6 for a in order})


def measure(out, full_parity, control):
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=game.ROOT, text=True).strip()

    revision = git("rev-parse", "HEAD")
    game.require(not git("status", "--porcelain"), "commit changes before timing")
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    cc = shutil.which(os.environ.get("CC", "clang"))
    spinel = shutil.which("spinel")
    game.require(cc and spinel, "need a C compiler and spinel on PATH")
    env.update(CC=cc, LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
               BENDER_NUM_THREADS="1", BENDER_TOOLS=str(game.ROOT / "tools"),
               BENDER_PATH=str(game.ROOT / "lib"), XDG_CACHE_HOME=str(out / "cache"))
    tools = {}
    for key, exe, flag in [("wpo", game.BENDER, "-v"), ("c", cc, "--version"),
                           ("spinel", spinel, "-v")]:
        tools[key] = subprocess.check_output([exe, flag], env=env, text=True,
                                             stderr=subprocess.STDOUT).strip().splitlines()[0]
    game.require(revision[:9] in tools["wpo"], "stale Bender driver")
    report = dict(revision=revision, tools=tools, driver=game.digest(game.BENDER),
                  host=platform.platform(), cpus=os.cpu_count(), units="ns",
                  stdin=game.write_verified_stdin(out / "input.fa"), cases={},
                  full_parity=full_parity, status="checking")

    def save():
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")

    for name, size in game.CASES.items():
        case = report["cases"][name] = build(out, name, env, spinel)
        case.update(input=size or "FASTA 400000", stdout=game.expected(name))
        for arm in (*ARMS, "vm", "forced"):
            execute(out, name, arm, env, True)
        print(name, "small outputs verified", flush=True)
        if full_parity:
            for arm in ("vm", "forced"):
                execute(out, name, arm, env, False)
        save()

    report["status"] = "timing"
    for name, case in report["cases"].items():
        for order in [ARMS, *permutations(ARMS)]:
            block = dict(load_before=os.getloadavg()[0])
            block["ns"] = {arm: execute(out, name, arm, env, False) for arm in order}
            block["load_after"] = os.getloadavg()[0]
            case["blocks"].append(block)
            save()
        case["median_ms"] = {a: median(b["ns"][a] for b in case["blocks"][1:]) / 1e6
                             for a in ARMS}
        print(name, case["median_ms"], flush=True)
    report["wpo_over"] = {a: geometric_mean(c["median_ms"]["wpo"] / c["median_ms"][a]
                                            for c in report["cases"].values())
                          for a in ("c", "spinel")}
    if control:
        report["permutation_control"] = permutation_control(out, env)
    report["status"] = "complete"
    save()
    print(report["wpo_over"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="new directory outside the checkout")
    parser.add_argument("--full-parity", action="store_true",
                        help="also run VM and forced recovery at performance sizes before timing")
    parser.add_argument("--permutation-control", action="store_true",
                        help="time the opt-in permutation template separately after the panel")
    args = parser.parse_args()
    measure(args.out.resolve(), args.full_parity, args.permutation_control)
