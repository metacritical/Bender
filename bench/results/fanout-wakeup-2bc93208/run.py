#!/usr/bin/env python3
"""C-inbox lost-wakeup fix: a319ce98 (before) vs 2bc93208 (after), plus the
pre-P2 baseline 7a5a7f84 for the fan-out gate. Reuses
bench/results/p2-f944b761/run.py's run() (env cleared, BENDER_NO_PROFILE=1,
load gate, failures kept), arms alternating per rep.
    python3 run.py --pre tmp/p2-base/bender --base tmp/p2-base-a319ce98/bender \
        --head tmp/p2-head-2bc93208/bender --out <dir>
"""
import argparse, importlib.util, json
from pathlib import Path
spec = importlib.util.spec_from_file_location("p2run", "bench/results/p2-f944b761/run.py")
p2 = importlib.util.module_from_spec(spec); spec.loader.exec_module(p2)
ap = argparse.ArgumentParser()
for k in ("pre", "base", "head", "out"): ap.add_argument("--" + k, required=True)
ap.add_argument("--reps", type=int, default=3)
a = ap.parse_args(); out = Path(a.out); (out / "logs").mkdir(parents=True, exist_ok=True)
arms = {"pre": a.pre, "base": a.base, "head": a.head}
(out / "run.json").write_text(json.dumps({k: {"path": v, "sha256": p2.sha(v)} for k, v in arms.items()}, indent=2))
fan = str(out / "fanout.ben")
rot = [["pre", "base", "head"], ["head", "base", "pre"], ["base", "head", "pre"]]
for r in range(a.reps):
    for arm in rot[r % 3]:
        for n in (2000, 20000):
            p2.run([arms[arm], fan, str(n), "5"], {}, out, f"fanout-{n}-{arm}-r{r}")
        p2.run([arms[arm], "bench/lanes-comms.ben", "200000", "2000"], {}, out, f"comms-{arm}-r{r}")
        p2.run([arms[arm], "bench/lanes-hop.ben", "100000"], {}, out, f"hop-{arm}-r{r}")
for r in range(a.reps):
    for arm in (["base", "head"] if r % 2 == 0 else ["head", "base"]):
        p2.run([arms[arm], "bench/cross-runtime/wave.ben", "1000000"], {"BENDER_LANES": "11"}, out, f"wave-1000000-{arm}-r{r}")
        p2.run([arms[arm], "bench/cross-runtime/wave-fenced.ben", "1000000"], {"BENDER_LANES": "11"}, out, f"fenced-1000000-{arm}-r{r}")
        p2.run([arms[arm], "test/lanes-1m-regression.ben"], {}, out, f"density-{arm}-r{r}", time_l=True)
