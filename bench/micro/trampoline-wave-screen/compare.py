#!/usr/bin/env python3
"""AI-authored comparison with the exact binaries from the archived wave panel."""

import argparse
import json
from pathlib import Path
import platform
import resource
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RUN = runpy.run_path(str(HERE / "run.py"))
BUILD = runpy.run_path(str(HERE / "build.py"))


def compare(out, archive):
    archived = json.loads((HERE / "build.json").read_text())
    historic = json.loads((HERE / "results.json").read_text())
    sha = RUN["sha256"]
    assert sha(RUN["WORKLOAD"]) == historic["workload_sha256"]
    assert all(sha(archive / k) == archived["sha256"][k] for k in ("bender", "witness"))
    assert subprocess.check_output(["cc", "--version"], text=True).strip() == archived["compiler"]
    state = subprocess.check_output(["git", "status", "--porcelain", "--", "src"], cwd=ROOT, text=True)
    if state:
        raise SystemExit("compare a clean runtime checkout")
    out.mkdir(parents=True, exist_ok=False)
    cc = ["cc", "-O2", "-g", "-std=c99", "-Wall", "-Wextra", "-Isrc/include", "-Isrc/conf",
          "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_ROOT_TURN_REUSE"]
    commands = []
    with (out / "build.log").open("wb") as log:
        def cmd(argv, **kwargs):
            commands.append(list(map(str, argv)))
            subprocess.run(argv, check=True, cwd=ROOT, stderr=log, **kwargs)

        with (out / "amalgamation.c").open("wb") as src:
            cmd([ROOT / "build/bender_boot", ".", "BENDER_PATH", "/usr/local/lib/bender"], stdout=src)
        (out / "witness.c").write_text(BUILD["witness"]((out / "amalgamation.c").read_text()))
        cmd([*cc, "-c", "src/mainclient/shell.c", "-o", out / "shell.o"])
        for name, src in (("bender", "amalgamation.c"), ("witness", "witness.c")):
            obj = out / (name + ".o")
            cmd([*cc, "-c", out / src, "-o", obj])
            cmd([*cc, "-rdynamic", "-o", out / name, obj, out / "shell.o", "-lm", "-lpthread", "-ldl"])

    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    arm_bins = {"archived": archive, "auto": out, "jit-off": out}
    report = {
        "authorship": "AI-authored same-host historical/current million-fiber rerun",
        "baseline": archived["head"], "revision": subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        "compiler": archived["compiler"], "workload_sha256": historic["workload_sha256"],
        "sha256": {a: {k: sha(d / k) for k in ("bender", "witness")} for a, d in arm_bins.items()},
        "commands": commands, "before": RUN["host"](), "smoke": {}, "blocks": [], "witness": {},
    }

    def save():
        (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")

    def trial(arm, n, block, kind="bender", audit=False):
        extra = {"BENDER_JIT": "off"} if arm == "jit-off" else {}
        if audit:
            extra["BENDER_JIT_REPORT"] = "1"
        row = RUN["trial"](n, "off", block, kind, binaries=arm_bins[arm], extra=extra)
        if not row["ok"]:
            report["failure"] = row
            save()
            raise SystemExit(f"{arm} failed the wave checks; see {out / 'receipt.json'}")
        print(n, block, kind, arm, row["phase"], flush=True)
        return row

    arms = tuple(arm_bins)
    report["smoke"] = {a: trial(a, 100_000, 0) for a in arms}
    save()
    for i in range(6):
        order = [arms[(i + j) % 3] for j in range(3)]
        if i >= 3:
            order.reverse()
        report["blocks"].append({"order": order, "rows": {a: trial(a, 1_000_000, i) for a in order}})
        save()
    report["witness"] = {
        a: trial(a, 1_000_000, 0, "witness", audit=a == "auto") for a in ("archived", "auto")}
    assert report["witness"]["archived"]["counts"] == report["witness"]["auto"]["counts"]
    assert sum(l.startswith("auto-jit:") for l in report["witness"]["auto"]["stderr"].splitlines()) == 1
    assert all(sha(d / k) == report["sha256"][a][k]
               for a, d in arm_bins.items() for k in ("bender", "witness"))
    report["comparisons"] = {
        a: RUN["summarize"]([{"off": b["rows"][a], "on": b["rows"]["auto"]} for b in report["blocks"]])
        for a in ("archived", "jit-off")
    }
    report["after"] = RUN["host"]()
    save()
    print(json.dumps(report["comparisons"], indent=2))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", required=True, type=Path, help="new experiment directory")
    ap.add_argument("--archive", required=True, type=Path, help="directory holding original bender and witness")
    args = ap.parse_args()
    if platform.system() != "Darwin":
        ap.error("this runner uses Darwin wait4 and memory_pressure")
    compare(args.out.resolve(), args.archive.resolve())
