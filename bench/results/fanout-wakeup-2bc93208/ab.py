#!/usr/bin/env python3
"""Focused A/B (after run.py, whose run saw load 5.1-10.9): hop and 1M wave,
a319ce98 vs 2bc93208, 5 alternating reps, same run() and load gate.
    python3 ab.py --base tmp/p2-base-a319ce98/bender --head tmp/p2-head-2bc93208/bender --out <dir>
"""
import argparse, importlib.util
from pathlib import Path
spec = importlib.util.spec_from_file_location("p2run", "bench/results/p2-f944b761/run.py")
p2 = importlib.util.module_from_spec(spec); spec.loader.exec_module(p2)
ap = argparse.ArgumentParser()
for k in ("base", "head", "out"): ap.add_argument("--" + k, required=True)
a = ap.parse_args(); out = Path(a.out)
arms = {"base": a.base, "head": a.head}
for r in range(5):
    for arm in (["base", "head"] if r % 2 == 0 else ["head", "base"]):
        p2.run([arms[arm], "bench/lanes-hop.ben", "100000"], {}, out, f"ab-hop-{arm}-r{r}")
        p2.run([arms[arm], "bench/cross-runtime/wave.ben", "1000000"], {"BENDER_LANES": "11"}, out, f"ab-wave-1000000-{arm}-r{r}")
