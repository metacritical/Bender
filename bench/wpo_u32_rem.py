"""Measure generated-C remainder selection on the pinned FASTA input.
Keep the resulting directory private. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
from statistics import median
import subprocess
from time import perf_counter_ns

from wpo_game_progress import BENDER, CASES, ROOT, command, digest, expected


def measure(out):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(CC="clang", LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
               BENDER_NUM_THREADS="1", BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(out / "cache"))
    version = subprocess.check_output([BENDER, "-v"], env=env, text=True).strip()
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    if rev[:9] not in version:
        raise RuntimeError("rebuild build/bender at the measured revision")
    pin = expected("fasta")
    size = str(CASES["fasta"])
    report = dict(revision=rev, version=version, input=size, expected=pin, builds={}, blocks=[])
    arms = ["wpo", "narrow"]
    for arm in arms:
        opts = {"BENDER_NATIVE_U32_REM": str(int(arm == "narrow"))}
        argv = command(ROOT, env["CC"], "fasta", arm)
        with (out / (arm + ".log")).open("wb") as log:
            subprocess.run(argv, cwd=out, env={**env, **opts}, check=True, timeout=180,
                           stdout=log, stderr=subprocess.STDOUT)
        code = out / (arm + "-native/native.c")
        if ("nx_u32_rem(" in code.read_text()) != (arm == "narrow"):
            raise RuntimeError("unexpected remainder selection")
        report["builds"][arm] = dict(argv=argv, options=opts, binary=digest(out / arm), source=digest(code))
    for i in range(-1, 12):
        order = arms if i < 0 or i % 2 == 0 else arms[::-1]
        elapsed = {}
        for name in order:
            start = perf_counter_ns()
            data = subprocess.check_output([out / name, size], cwd=out, env=env, timeout=90)
            elapsed[name] = (perf_counter_ns() - start) / 1e6
            if sha256(data).hexdigest() != pin:
                raise ValueError(f"{name} output mismatch at block {i}")
        if i >= 0:
            report["blocks"].append(dict(order=order, ms=elapsed))
    report["medians"] = {name: median(b["ms"][name] for b in report["blocks"]) for name in arms}
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["medians"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    measure(parser.parse_args().out.resolve())
