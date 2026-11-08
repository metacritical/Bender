#!/usr/bin/env python3
"""Profiler GC-root fix: a319ce98 (before) vs 14d123fd (after).
Reuses bench/results/p2-f944b761/run.py's run() (env cleared, load gate,
failures kept). Profiler on = default; off = BENDER_NO_PROFILE=1.
    python3 run.py --base tmp/p2-base-a319ce98/bender --head tmp/p2-head-14d123fd/bender --out <dir>
"""
import argparse, importlib.util, json, sys
from pathlib import Path
spec = importlib.util.spec_from_file_location("p2run", "bench/results/p2-f944b761/run.py")
p2 = importlib.util.module_from_spec(spec); spec.loader.exec_module(p2)
ap = argparse.ArgumentParser()
ap.add_argument("--base", required=True); ap.add_argument("--head", required=True)
ap.add_argument("--out", required=True); ap.add_argument("--reps", type=int, default=3)
a = ap.parse_args(); out = Path(a.out); (out / "logs").mkdir(parents=True, exist_ok=True)
arms = {"base": a.base, "head": a.head}
(out / "run.json").write_text(json.dumps({k: {"path": v, "sha256": p2.sha(v)} for k, v in arms.items()}, indent=2))
probe = str(out / "prof-probe.ben")
for r in range(a.reps):
    for arm in (["base", "head"] if r % 2 == 0 else ["head", "base"]):
        for prof in (True, False):
            tag = "on" if prof else "off"
            p2.run([arms[arm], "bench/lanes-comms.ben", "20000", "200"], {}, out,
                   f"comms-{arm}-{tag}-r{r}", profile=prof, timeout=1800)
            for n in (5000, 10000):
                # prof-probe turns the profiler on itself; BENDER_NO_PROFILE=1 in both
                p2.run([arms[arm], probe, str(n), tag], {}, out, f"probe-{n}-{arm}-{tag}-r{r}")
