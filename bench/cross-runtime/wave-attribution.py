"""AI-authored old/current and scheduler-setting A/B on the unchanged wave."""
import argparse
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
from tempfile import TemporaryDirectory

HERE = Path(__file__).resolve().parent
REFRESH = runpy.run_path(str(HERE / "refresh-wave.py"))
WAVE = REFRESH["WAVE"]
SOURCE = HERE / "wave-fiber.ben"
RSS_KIB = REFRESH["RSS_KIB"]


def screen(out, revisions, hops, rounds):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("BENDER_", "JANET_", "ERL_", "WAVE_"))}
    arms, versions = {}, {}
    for label, vm in revisions:
        version = REFRESH["command"]([vm, "--version"], env).stdout.strip()
        if version.endswith("-local"):
            raise ValueError(f"{label}: unexpectedly built {version}")
        versions[label] = {"version": version, "sha256": REFRESH["sha"](vm)}
        arms[label + "-default"] = ([vm, "--no-jit", SOURCE], {}, False)
    current_label, current = revisions[-1]
    for name, controls in (
        ("runnext-off", {"BENDER_SCHED_RUNNEXT": "0"}),
        ("fairtick-off", {"BENDER_SCHED_FAIRTICK": "0"}),
        ("cooperative", {"BENDER_TIMESLICE": "0"}),
    ):
        arms[current_label + "-" + name] = ([current, "--no-jit", SOURCE], controls, False)
    report = {"schema": 1, "hops": hops, "rounds": rounds, "runtime_builds": versions,
              "source_sha256": REFRESH["sha"](SOURCE), "hops_scope": "fresh serial dependency chain",
              "checks": {}, "blocks": [], "instructions": {}, "audits": {}}

    def save():
        (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")

    with TemporaryDirectory(prefix="wave-attribution-", dir=out) as temp:
        work = Path(temp)
        refs, report["builds"] = REFRESH["REFS"]["build_references"](work, env)
        for name in ("go", "erlang"):
            cmd, controls = refs[name]
            arms[name] = (cmd, controls, True)

        def trial(label, block, n):
            cmd, overrides, reference = arms[label]
            return WAVE["trial"](n, "off", block, "bender", SOURCE, binaries=work,
                                 extra=overrides, command=[*cmd, n], reference=reference,
                                 rss_limit_kib=RSS_KIB)

        for label in arms:
            report["checks"][label] = trial(label, -1, min(hops, 10_000))
        save()
        if not all(r["ok"] for r in report["checks"].values()):
            raise ValueError("check-size failure; see receipt.json")
        names = tuple(arms)
        for i in range(rounds):
            order = [names[(i + (j if i % 2 == 0 else -j)) % len(names)] for j in range(len(names))]
            block = {"order": order, "rows": {}}
            report["blocks"].append(block)
            for label in order:
                row = trial(label, i, hops)
                block["rows"][label] = row
                save()
                print(i, label, row["ok"], row.get("phase", row.get("guard")), flush=True)
        # Untimed attribution counters: score wall milliseconds only above.
        for label in names:
            cmd, overrides, reference = arms[label]
            if reference:
                continue
            usage = work / f"{label}.time"
            p = REFRESH["command"](["/usr/bin/time", "-l", "-o", usage, *cmd, str(hops)],
                                   {**env, "BENDER_NO_PROFILE": "1", "BENDER_LANES": "0",
                                    "BENDER_ROOT_TURN_REUSE": "0", **overrides}, limit=120)
            if p.stdout != f"fibers={hops} result={hops}\n":
                raise ValueError(f"instruction audit output mismatch: {label}")
            raw = usage.read_text()
            m = re.search(r"^\s*(\d+)\s+instructions retired$", raw, re.M)
            report["instructions"][label] = int(m[1]) if m else None
        report["medians"] = REFRESH["medians"](report["blocks"])
        save()
    return report["medians"]


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--runtime", action="append", required=True, help="SHORT_SHA=PATH_TO_BENDER (current last)")
    p.add_argument("--hops", type=int, default=1_000_000)
    p.add_argument("--rounds", type=int, default=5)
    a = p.parse_args()
    if len(a.runtime) < 2 or not (1 <= a.hops <= 1_000_000 and 1 <= a.rounds <= 20):
        p.error("need at least two runtimes, 1–1,000,000 hops and 1–20 rounds")
    revisions = []
    for row in a.runtime:
        label, vm = row.split("=", 1)
        revisions.append((label, Path(vm).resolve(strict=True)))
    print(json.dumps(screen(a.out, revisions, a.hops, a.rounds), indent=2))
