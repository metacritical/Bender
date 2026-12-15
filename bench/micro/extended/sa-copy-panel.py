"""AI-authored check-size I1 profile, P7 facts and S3 copy census panel."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess


EXT = Path(__file__).resolve().parent
ROOT = EXT.parents[2]
PAIR = runpy.run_path(str(EXT / "idiomatic-compare.py"))


def run(exe, cwd, env, log, *args, allowed_warning=None):
    argv = [str(exe), "--no-jit", *map(str, args)]
    log.with_suffix(".cmd.json").write_text(json.dumps({"argv": argv, "cwd": str(cwd)}) + "\n")
    stdout = log.with_suffix(".out")
    stderr = log.with_suffix(".err")
    with stdout.open("wb") as out, stderr.open("wb") as err:
        subprocess.run(argv, env=env, cwd=cwd, stdin=subprocess.DEVNULL, stdout=out,
                       stderr=err, check=True, timeout=300)
    warnings = stderr.read_bytes().splitlines()
    if warnings and warnings != [allowed_warning]:
        raise ValueError(f"unexpected diagnostics in {stderr}")
    return stdout


def panel(exe, dest):
    dest.mkdir(parents=True, exist_ok=False)
    digest = hashlib.sha256(exe.read_bytes()).hexdigest()
    (dest / "compiler.sha256").write_text(digest + "\n")
    clean = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    tools = ROOT / "tools"
    base = dict(clean, **PAIR["BENCH_ENV"], BENDER_TOOLS=str(tools))
    reports = []
    for name, entry, args, _, expected, cmp, tol, (_, src) in PAIR["manifest_rows"](EXT, "check", []):
        out = dest / name
        out.mkdir()
        cwd = Path(entry["cwd"].format(ext=EXT, out=out, src=src.parent))
        profile = out / "profile.jdn"
        train = {**base, **entry["env"], "BENDER_PROFILE": "1", "BENDER_PROFILE_OUT": str(profile)}
        train.pop("BENDER_NO_PROFILE", None)
        vm = run(exe, cwd, train, out / "vm", src, *args)
        if not PAIR["verify"](vm.read_bytes(), expected, cmp, tol) or not profile.stat().st_size:
            raise ValueError(f"{name}: VM output mismatch or empty profile")
        # The two count-flips arities share a name. P7 deliberately omits both.
        warning = (f"callgraph: profile retention refused for {src} count-flips: "
                   "duplicate identity or definition").encode() if name == "fannkuch-redux" else None
        facts = run(exe, ROOT, dict(base, BENDER_FACTS_REPORT="1"), out / "facts",
                    tools / "callgraph.ben", src, "--profile", profile, allowed_warning=warning)
        reports.append(run(exe, ROOT, base, out / "census", tools / "sa-copy-census.ben", facts))
    summary = run(exe, ROOT, base, dest / "summary", EXT / "sa-copy-summary.ben", *reports)
    if hashlib.sha256(exe.read_bytes()).hexdigest() != digest:
        raise ValueError("compiler changed during profiling")
    print(summary.read_text(), end="")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--out", type=Path, default=ROOT / "build/sa-copy-panel")
    args = parser.parse_args()
    panel(args.exe.resolve(), args.out.resolve())
