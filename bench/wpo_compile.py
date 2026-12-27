"""AI-authored isolated native build measurement. One fresh process per run."""
import argparse
import json
import os
from pathlib import Path
import platform
import resource
import subprocess
import sys
import time


def measure(compiler, source, output, tools=None, pre_cc_gc=False, jobs=None):
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    stages = output / "stages.tsv"
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_WPO_TIMINGS=str(stages), BENDER_NO_PROFILE="1",
               XDG_CACHE_HOME=str(output / "cache"))
    if tools:
        env["BENDER_TOOLS"] = str(tools.resolve())
    if pre_cc_gc:
        env["BENDER_AOT_PRE_CC_GC"] = "1"
    if jobs is not None:
        env["BENDER_AOT_JOBS"] = str(jobs)
    command = [str(compiler.resolve()), "--aot", str(source.resolve()), "--native",
               "--no-auto-pgo", "-o", str(output / "app")]
    report = dict(command=command, pre_cc_gc=pre_cc_gc, jobs=jobs, host=platform.platform(), cc=env.get("CC", "cc"),
                  source_directory=str(source.resolve().parent))
    if tools:
        report["tools"] = env["BENDER_TOOLS"]
    with (output / "build.log").open("wb") as log:
        start = time.monotonic()
        proc = subprocess.Popen(command, cwd=source.resolve().parent, env=env,
                                stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                start_new_session=bool(tools))
        if tools:
            with (output / "rss.tsv").open("w") as samples:
                samples.write("seconds\tcompiler_kib\tgroup_kib\tlast_completed_stage\n")
                while True:
                    finished, status, usage = os.wait4(proc.pid, os.WNOHANG)
                    if finished:
                        break
                    rows = subprocess.check_output(["ps", "-axo", "pgid=,pid=,rss="], text=True)
                    group = {int(pid): int(rss) for pg, pid, rss in
                             (line.split() for line in rows.splitlines()) if int(pg) == proc.pid}
                    lines = stages.read_text().splitlines() if stages.exists() else []
                    last = lines[-1].split("\t")[0] if lines else "startup"
                    print(time.monotonic() - start, group.get(proc.pid, 0), sum(group.values()),
                          last, sep="\t", file=samples, flush=True)
                    time.sleep(0.5)
        else:
            _, status, usage = os.wait4(proc.pid, 0)
        proc.returncode = os.waitstatus_to_exitcode(status)
        report.update(wall_seconds=time.monotonic() - start, exit=proc.returncode,
                      user_seconds=usage.ru_utime, system_seconds=usage.ru_stime,
                      peak_rss_bytes=usage.ru_maxrss * (1 if sys.platform == "darwin" else 1024))
    (output / "summary.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report))
    if proc.returncode:
        raise SystemExit(f"build failed: see {output / 'build.log'}")
    if not stages.is_file():
        raise SystemExit("missing stage measurements; rebuild the instrumented compiler")
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--compiler", type=Path, default=Path("build/bender"))
    args = parser.parse_args()
    measure(args.compiler, args.source, args.out)
