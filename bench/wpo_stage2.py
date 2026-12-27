"""AI-authored paired measurement of the optional native optimizer bootstrap."""
import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]


def measured(command, env, log):
    with log.open("wb") as stream:
        start = time.monotonic()
        with subprocess.Popen(command, cwd=ROOT, env=env, stdout=stream,
                              stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL) as proc:
            _, status, usage = os.wait4(proc.pid, 0)
            proc.returncode = os.waitstatus_to_exitcode(status)
            elapsed = time.monotonic() - start
            if proc.returncode:
                raise RuntimeError(f"{command} failed: see {log}")
    return {"seconds": elapsed, "peak_rss_bytes": usage.ru_maxrss * (1 if sys.platform == "darwin" else 1024)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--repeats", type=int, default=4)
    parser.add_argument("--source", type=Path, default=ROOT / "test/fixtures/wpo-stage2.ben")
    args = parser.parse_args()
    if args.repeats < 2:
        parser.error("use at least two alternating blocks")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_WPO_INCREMENTAL="0", BENDER_NATIVE_TVEC="1",
               BENDER_NATIVE_TVEC_REGION="1", XDG_CACHE_HOME=str(out / "cache"))
    # Start with an up-to-date Stage 1. Only charge the extra bootstrap.
    bootstrap = measured(["make", "wpo-stage2"], env, out / "bootstrap.log")
    first = ROOT / "build/bender"
    second = ROOT / "build/bender-stage2"
    modes = {"stage1": first, "disabled": second, "stage2": second}
    source = args.source.resolve()
    oracle = subprocess.check_output([first, source], env=env, cwd=ROOT)
    rows = []
    for block in range(args.repeats):
        for name in (list(modes) if block % 2 == 0 else list(reversed(modes))):
            stem = out / f"{block}-{name}"
            timing = stem.with_suffix(".tsv")
            local = dict(env, BENDER_WPO_TIMINGS=str(timing),
                         BENDER_STAGE2_DISABLE=str(int(name == "disabled")))
            command = [modes[name], "--aot", source, "--native", "--no-auto-pgo", "-o", stem]
            row = measured(command, local, stem.with_suffix(".log"))
            stages = [line.split("\t") for line in timing.read_text().splitlines()]
            analysis, = [float(s[1]) for s in stages if s[0] == "callgraph.ben"]
            if subprocess.check_output([stem], env=env, cwd=ROOT) != oracle:
                raise RuntimeError(f"program output mismatch: {stem}")
            rows.append(dict(row, block=block, mode=name, analysis_seconds=analysis))
    summary = {name: {field: statistics.median(r[field] for r in rows if r["mode"] == name)
                      for field in ("seconds", "analysis_seconds", "peak_rss_bytes")} for name in modes}
    report = dict(source=str(source), bootstrap=bootstrap, rows=rows, medians=summary,
                  binary_bytes={name: exe.stat().st_size for name, exe in modes.items()})
    (out / "measurements.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
