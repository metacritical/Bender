"""AI-authored serial comparison of partitioned and cached native builds."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if not 2 <= args.jobs <= 64:
        parser.error("expected 2..64 jobs")
    root = args.out.resolve()
    root.mkdir(parents=True)
    source = args.source.resolve()
    compiler = Path("build/bender").resolve()
    command = [compiler, "--aot", source, "--native", "--no-auto-pgo", "-o", root / "app"]
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_AOT_TASK_TRACE="1", XDG_CACHE_HOME=str(root / "cache"))
    for label, parts, jobs, reuse in [
        ("serial", 1, 1, 0), ("split-serial", args.jobs, 1, 0),
        ("parallel", args.jobs, args.jobs, 0), ("cold", args.jobs, args.jobs, 1),
        ("warm", args.jobs, args.jobs, 1),
    ]:
        stages = root / (label + ".tsv")
        log = root / (label + ".log")
        env.update(BENDER_AOT_PARTITIONS=str(parts), BENDER_AOT_JOBS=str(jobs),
                   BENDER_WPO_INCREMENTAL=str(reuse), BENDER_WPO_TIMINGS=str(stages))
        with log.open("wb") as stream:
            start = time.monotonic()
            result = subprocess.run(command, env=env, cwd=source.parent, stdin=subprocess.DEVNULL,
                                    stdout=stream, stderr=subprocess.STDOUT)
            elapsed = time.monotonic() - start
        if result.returncode:
            raise SystemExit(f"{label} failed: {log}")
        rows = stages.read_text().splitlines()
        totals = {name: float(seconds) for name, seconds, _ in (r.split("\t") for r in rows)}
        text = log.read_text(errors="replace")
        data = dict(stage=label, jobs=jobs, wall=elapsed, cc_link=totals["cc-link"],
                    analysis_emit=totals["callgraph.ben"], hits=text.count("wpo-cache object hit"),
                    misses=text.count("wpo-cache object miss"), link_hit="wpo-cache link hit" in text,
                    launches=text.count("aot-task-start "), parts=1 + len(list(
                        (root / "app-native").glob("native-part-*.c"))))
        print(json.dumps(data), flush=True)
        (root / (label + ".json")).write_text(json.dumps(data, indent=2) + "\n")
        if label == "parallel" and (data["parts"] < 2 or data["launches"] < 4):
            raise SystemExit("no parallel partition plan executed")
        if label == "warm" and (data["launches"] or not data["link_hit"]):
            raise SystemExit(f"warm build performed work; inspect {log}")


if __name__ == "__main__":
    main()
