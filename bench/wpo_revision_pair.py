"""Interleave two clean Stage 1 checkouts with one C build on the nine Game inputs.

The optional controls run separately and do not affect the nine medians.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from itertools import permutations
import json
import os
from pathlib import Path
import platform
import shutil
from statistics import geometric_mean, median
import subprocess

import wpo_game_progress as game
from wpo_c_paired import execute, permutation_control


ARMS = ("before", "wpo", "c")


def checkout(root, env):
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=root, text=True).strip()

    revision = git("rev-parse", "HEAD")
    game.require(not git("status", "--porcelain"), f"dirty checkout: {root}")
    exe = root / "build/bender"
    version = subprocess.check_output([exe, "-v"], env=env, text=True).strip()
    game.require(revision[:9] in version, f"stale compiler: {version}")
    return dict(revision=revision, version=version, driver=game.digest(exe))


def compile_arm(work, name, root, arm, env, flags=None):
    command = game.command(root, env["CC"], name, arm)
    build_env = dict(env, BENDER_TOOLS=str(root / "tools"), BENDER_PATH=str(root / "lib"),
                     XDG_CACHE_HOME=str(work / "cache" / arm), **(flags or {}))
    with (work / f"{arm}.log").open("xb") as log:
        subprocess.run(command, env=build_env, cwd=work, stdout=log,
                       stderr=subprocess.STDOUT, check=True, timeout=300)
    info = dict(binary=game.digest(work / arm), flags=flags or {})
    if arm != "c":
        code = work / f"{arm}-native/native.c"
        data = code.read_bytes()
        info.update(generated=game.digest(code), sites=game.sites(code),
                    permutation=b"nxir_exec_" in data,
                    fills=data.count(b"/* WPO i32 full overwrite */"),
                    reuse=data.count(b"if (bender_native_table_get_reuse("))
    return info


def table_control(out, root, env):
    name = "k-nucleotide"
    flags = {"BENDER_WPO_TABLE_HIT": "1", "BENDER_WPO_TABLE_REUSE": "1"}
    info = compile_arm(out / name, name, root, "tables", env, flags)
    game.require(info["sites"]["table"] > 0, "no table-hit sites")
    for small in (True, False):
        execute(out, name, "tables", env, small)
        execute(out, name, "tables", dict(env, BENDER_NATIVE_FORCE_DEOPT="1"), small)
    arms = ("wpo", "tables")
    blocks = [{a: execute(out, name, a, env, False) for a in order}
              for order in [arms, *([arms, arms[::-1]] * 3)]]
    return dict(**info, ns=blocks,
                median_ms={a: median(b[a] for b in blocks[1:]) / 1e6 for a in arms})


def measure(before, after, out, controls, full_parity):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    cc = shutil.which(os.environ.get("CC", "clang"))
    game.require(cc, "need a host C compiler")
    env.update(CC=cc, LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
               BENDER_NUM_THREADS="1", XDG_CACHE_HOME=str(out / "cache"))
    roots = {"before": before, "wpo": after, "c": after}
    tools = {arm: checkout(roots[arm], env) for arm in ARMS[:2]}
    tools["c"] = subprocess.check_output([cc, "--version"], text=True).splitlines()[0]
    out.mkdir(parents=True)
    report = dict(tools=tools, host=platform.platform(), cpus=os.cpu_count(), units="ns",
                  stdin=game.write_verified_stdin(out / "input.fa"), cases={}, status="building")
    if full_parity:
        report["full_parity"] = True

    def save():
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")

    for name, size in game.CASES.items():
        work = out / name
        work.mkdir()
        sources = game.sources(name)
        for root in (before, after):
            game.require(all(game.digest(root / p) == h for p, h in sources.items()),
                         f"{name}: different source files")
        builds = {a: compile_arm(work, name, roots[a], a, env) for a in ARMS}
        game.require(not builds["wpo"]["permutation"], f"{name}: unexpected template")
        for arm in ARMS:
            execute(out, name, arm, env, True)
            if arm != "c":
                forced = dict(env, BENDER_NATIVE_FORCE_DEOPT="1")
                execute(out, name, arm, forced, True)
                if full_parity:
                    execute(out, name, arm, forced, False)
        if full_parity:
            vm_env = dict(env, BENDER_TOOLS=str(after / "tools"), BENDER_PATH=str(after / "lib"))
            for small in (True, False):
                execute(out, name, "vm", vm_env, small, after)
        report["cases"][name] = dict(input=size or "FASTA 400000", sources=sources,
                                     stdout=game.expected(name), builds=builds, blocks=[])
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
    report["over_c"] = {a: geometric_mean(c["median_ms"][a] / c["median_ms"]["c"]
                                          for c in report["cases"].values()) for a in ARMS[:2]}
    if controls:
        env.update(BENDER_TOOLS=str(after / "tools"), BENDER_PATH=str(after / "lib"))
        report["permutation_control"] = permutation_control(out, env, after)
        report["table_control"] = table_control(out, after, env)
    report["status"] = "complete"
    save()
    print(report["over_c"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("--before", "--after", "--out"):
        parser.add_argument(option, type=Path, required=True)
    parser.add_argument("--controls", action="store_true")
    parser.add_argument("--full-parity", action="store_true",
                        help="also check both forced images and the later VM at performance sizes")
    args = parser.parse_args()
    measure(args.before.resolve(), args.after.resolve(), args.out.resolve(), args.controls, args.full_parity)
