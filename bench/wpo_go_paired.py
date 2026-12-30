"""Pair Go with five unchanged WPO images from a local nine-input run.

Use only your own trusted build directory. The Go sources are the original
AI-authored comparison ports, built individually. Timing and validation
runner AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
import json
import os
from pathlib import Path
import platform
import shutil
from statistics import geometric_mean, median
import subprocess

import wpo_game_progress as game
from wpo_spinel_paired import execute


CASES = ("mandelbrot", "spectralnorm", "fannkuch", "binary-trees", "nbody")


def measure(panel, out):
    report = json.loads((panel / "results.json").read_text())
    game.require(report["status"] == "complete" and report["full_parity"],
                 "first run bench-wpo-spinel-paired with --full-parity")
    game.require(report["host"] == platform.platform(), "host changed")
    go = shutil.which("go")
    game.require(go, "Go compiler required")
    env = {key: val for key, val in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_", "GO"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
               GOMAXPROCS="1", GOENV="off", GOTOOLCHAIN="local", LC_ALL="C")
    result = dict(host=report["host"], revision=report["revision"], units="ns",
                  go=subprocess.check_output([go, "version"], env=env, text=True).strip(),
                  gomaxprocs=1, cases={})
    out.mkdir(parents=True)
    for name in CASES:
        control = report["cases"][name]
        work = out / name
        work.mkdir()
        src = game.GAME / f"ports/go/{name}.go"
        for path, digest in game.sources(name).items():
            game.require(control["sources"][path] == digest, f"{name}: source changed")
        game.require(control["input"] == game.CASES[name] and control["stdout"] == game.expected(name),
                     f"{name}: workload changed")
        shutil.copy2(panel / name / "wpo", work / "wpo")
        game.require(game.digest(work / "wpo") == control["binaries"]["wpo"], f"{name}: WPO image changed")
        subprocess.run([go, "build", "-o", work / "go", src], env=env, check=True, timeout=300)
        arms = ("wpo", "go")
        for arm in arms:
            execute(out, name, arm, env, True)
        blocks = []
        for order in [arms, *([arms, arms[::-1]] * 3)]:
            before = os.getloadavg()[0]
            times = {a: execute(out, name, a, env, False) for a in order}
            blocks.append(dict(ns=times, load_before=before, load_after=os.getloadavg()[0]))
        result["cases"][name] = dict(
            input=control["input"], stdout=control["stdout"], go_source=game.digest(src),
            binaries={a: game.digest(work / a) for a in arms}, blocks=blocks,
            median_ms={a: median(b["ns"][a] for b in blocks[1:]) / 1e6 for a in arms})
    result["wpo_over_go"] = geometric_mean(
        c["median_ms"]["wpo"] / c["median_ms"]["go"] for c in result["cases"].values())
    (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    print(result["go"], "WPO / Go", result["wpo_over_go"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--panel", required=True, type=Path, help="trusted Spinel panel directory")
    parser.add_argument("--out", required=True, type=Path, help="new output directory")
    args = parser.parse_args()
    measure(args.panel.resolve(), args.out.resolve())
