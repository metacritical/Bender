"""AI-authored offline verifier for paired decoder and array prefix captures."""
import argparse
import csv
import io
import json
import math
from pathlib import Path
import re
import statistics

import wpo_range_guards as guards


FIELDS = ("revision", "workload", "n", "sites", "block", "position", "arm", "elapsed_ms")
MODES = {"decode": (("shift", "decode"), guards.compare_decoders, guards.verify_decode_probes),
         "prefix": (("previous", "corrected"), guards.prefix.compare_prefixes, guards.verify_prefix_probes)}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_samples(item, revision, name, arms):
    rows = item["samples"]
    if not item["sites"]:
        require(rows == [] and not {"wins", "median_ms", "probe_checks", "probes"} & item.keys(),
                "scored a workload without changed sites")
        return
    require(len(rows) == 24, "expected twelve pairs")
    values = {arm: [] for arm in arms}
    for index, row in enumerate(rows):
        block, position = divmod(index, 2)
        arm = arms[position ^ (block % 2)]
        ms = row["elapsed_ms"]
        require(type(ms) in (int, float) and math.isfinite(ms) and ms > 0, "invalid time")
        expected = (revision, name, guards.SIZES[name][1], item["sites"], block + 1, position + 1, arm, ms)
        require(row == dict(zip(FIELDS, expected)), f"wrong sample at {name}/{index}")
        values[arm].append(ms)
    require(item["median_ms"] == {arm: statistics.median(v) for arm, v in values.items()}
            and item["wins"] == sum(b < a for a, b in zip(*values.values())), "summary mismatch")


def verify_logs(work, item, code, sizes, verify):
    require(item["probes"].keys() == code.keys(), "probe arms differ")
    logs = {n: {} for n in sizes}
    for arm in code:
        probe = item["probes"][arm]
        require(set(probe["runs"]) == set(map(str, sizes)), "need both input sizes")
        guards.check_artifacts({"binary": work / (arm + "-probe")}, probe)
        require(probe["binary"] != item["builds"][arm]["binary"], "timing used probe image")
        command = probe["command"]
        required = ["-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-DBENDER_NATIVE_TELEMETRY=0",
                    "-DBENDER_AOT_NATIVE_INIT", "-ffp-contract=off"]
        require(all(command.count(flag) == 1 for flag in required)
                and command[-2] == "-o" and Path(command[-1]).name == arm + "-probe",
                "wrong instrumentation")
        for n in sizes:
            run = probe["runs"][str(n)]
            log = work / f"{arm}-probe-{n}.log"
            require(run["log"] == log.name, "wrong probe log")
            guards.check_artifacts({"stderr": log}, run)
            logs[n][arm] = log.read_bytes()
    actual = verify(code, item["sites"], logs)
    require(json.loads(json.dumps(actual)) == item["probe_checks"], "counter summary mismatch")


def validate(root, mode):
    arms, compare, verify = MODES[mode]
    report = json.loads((root / "results.json").read_text())
    rev = report["revision"]
    version = report["compiler"].split("-")[-1]
    require(re.fullmatch("[0-9a-f]{40}", rev) and len(version) >= 7 and rev.startswith(version)
            and guards.git("rev-parse", "--verify", rev + "^{commit}").decode().strip() == rev,
            "unknown build revision")
    module = guards.prefix.MODULE if mode == "prefix" else None
    require(report["replaced_module"] == module
            and report["previous_emitter"] == (guards.prefix.BASE if module else rev), "wrong control")
    require(report["workloads"].keys() == guards.SIZES.keys(), "missing or extra workload")
    out = io.StringIO()
    writer = csv.DictWriter(out, fieldnames=FIELDS, lineterminator="\n")
    writer.writeheader()
    for name, sizes in guards.SIZES.items():
        work = root / name
        item = report["workloads"][name]
        expected = {str(n): guards.digest(guards.GAME / "expected" / sub / f"{name}.{n}.out")
                    for n, sub in zip(sizes, ("", "perf"))}
        require(item["expected"] == expected and item["source"] == guards.digest(guards.GAME / (name + ".ben")),
                "workload or expected output changed")
        require(set(item["builds"]) == set(arms), "unexpected arms")
        code = {}
        for i, arm in enumerate(arms):
            build = item["builds"][arm]
            artifacts = guards.artifacts(work, arm)
            guards.check_artifacts(artifacts, build)
            code[arm] = artifacts["native"].read_bytes()
            require(build["command"][1] == "build" and Path(build["command"][2]).name == name + ".ben"
                    and build["command"][3:-1] == ["--wpo", "--no-incremental", "--no-jit", "--no-pgo", "-o"]
                    and Path(build["command"][-1]).name == arm, "wrong compiler options")
            settings = build["settings"]
            require(Path(settings["BENDER_TOOLS"]).parts[-2:] == (arm, "tools")
                    and Path(settings["XDG_CACHE_HOME"]).parts[-2:] == (arm, "cache")
                    and {k: v for k, v in settings.items() if k not in ("BENDER_TOOLS", "XDG_CACHE_HOME")}
                    == ({} if module else {"BENDER_WPO_RANGE_DECODE": str(i)}),
                    "unexpected switch")
            tools = dict(emitter=guards.EMITTER, integer=guards.INTEGER)
            if module:
                tools["bounds"] = module
            for key, path in tools.items():
                source = guards.prefix.BASE if i == 0 and path == module else rev
                require(guards.sha256(guards.git("show", source + ":" + path)) == build[key],
                        f"{arm}: emitter digest differs from {source}:{path}")
        sites = compare(*code.values())
        require(sites == item["sites"], "site count mismatch")
        if sites:
            verify_logs(work, item, code, sizes, verify)
        verify_samples(item, rev, name, arms)
        writer.writerows(item["samples"])
    require(any(item["sites"] for item in report["workloads"].values()), "no qualified samples")
    data = out.getvalue().encode()
    require(data == (root / "timings.csv").read_bytes(), "timings.csv differs from verified samples")
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=MODES)
    parser.add_argument("capture", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    data = validate(args.capture, args.mode)
    with args.output.open("xb") as stream:
        stream.write(data)
    print("Verified", data.count(b"\n") - 1, "launches:", guards.sha256(data))
