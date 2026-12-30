"""AI-authored runner: compile a trusted Spec driver and replay identical data."""
import argparse
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "build" / ("bender.exe" if os.name == "nt" else "bender")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("--corpus", required=True, type=Path, help="path for failing rows")
    p.add_argument("--replay", type=Path, help="use a saved corpus instead of generating")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--trials", type=int, default=100)
    p.add_argument("--shrink-budget", type=int, default=30)
    args = p.parse_args()
    if not (0 <= args.shrink_budget <= 100000 and 1 <= args.trials <= 100000
            and 0 <= args.seed <= 2147483647):
        p.error("invalid budget or seed")
    env = dict(os.environ, BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"))
    src = args.source.resolve(strict=True)
    corpus = args.corpus.resolve()
    with TemporaryDirectory() as temp:
        work = Path(temp).resolve()
        cases = args.replay.resolve(strict=True) if args.replay else work / "inputs.bin"
        if not args.replay:
            subprocess.run([VM, src, "generate", cases, "-", str(args.trials), str(args.seed)],
                           cwd=ROOT, env=env, check=True)
        images = []
        for name, flag in [("aot", "--no-wpo"), ("wpo", "--wpo")]:
            image = work / (name + VM.suffix)
            build = subprocess.run([VM, "build", src, "--release", flag, "--no-pgo",
                                    "--no-incremental", "-o", image],
                                   cwd=ROOT, env=env, capture_output=True)
            if build.returncode:
                details = (build.stdout + build.stderr).decode(errors="replace")
                raise SystemExit(f"{name} build exited {build.returncode}:\n{details[-4000:]}")
            images.append(image)
        result = subprocess.run([VM, ROOT / "tools/spec-modes.ben", VM, src, *images, cases,
                                 work, corpus, str(args.shrink_budget)], cwd=ROOT, env=env)
        raise SystemExit(result.returncode)


if __name__ == "__main__":
    main()
