"""AI-authored offline verifier for paired decoder and array prefix captures."""
import argparse
import csv
import io
import json
import math
from pathlib import Path
import re
import statistics
import subprocess

import wpo_range_guards as guards


FIELDS = guards.TIMING_FIELDS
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
    _, large = guards.expected_paths(name)
    values = {arm: [] for arm in arms}
    for index, row in enumerate(rows):
        block, position = divmod(index, 2)
        arm = arms[position ^ (block % 2)]
        ms = row["elapsed_ms"]
        require(type(ms) in (int, float) and math.isfinite(ms) and ms > 0, "invalid time")
        expected = (revision, name, large, item["sites"], block + 1, position + 1, arm, ms)
        require(row == dict(zip(FIELDS, expected)), f"wrong sample at {name}/{index}")
        values[arm].append(ms)
    require(item["median_ms"] == {arm: statistics.median(v) for arm, v in values.items()}
            and item["wins"] == sum(b < a for a, b in zip(*values.values())), "summary mismatch")


def verify_logs(work, item, code, sizes, verify, *, expected=None):
    require(item["probes"].keys() == code.keys(), "probe arms differ")
    logs = {n: {} for n in sizes}
    for arm in code:
        probe = item["probes"][arm]
        build = item["builds"][arm]
        require(set(probe["runs"]) == set(map(str, sizes)), "need both input sizes")
        guards.check_artifacts({"binary": work / (arm + "-probe")}, probe)
        require(probe["binary"] != build["binary"], "timing used probe image")
        command = probe["command"]
        required = ["-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-DBENDER_NATIVE_TELEMETRY=0",
                    "-DBENDER_AOT_NATIVE_INIT", "-ffp-contract=off"]
        require(all(command.count(flag) == 1 for flag in required)
                and command[-2] == "-o" and Path(command[-1]).name == arm + "-probe",
                "wrong instrumentation")
        if expected is not None:
            build_command = build["command"]
            paths = guards.artifacts(Path(build_command[-1]).parent, arm)
            sources = [str(paths["launcher"]), str(paths["native"]),
                       str(Path(build_command[0]).with_name("libbender.a"))]
            require(any(command[i:i + len(sources)] == sources for i in range(len(command))),
                    f"{arm}: probe relink does not use the captured sources")
        for n in sizes:
            run = probe["runs"][str(n)]
            log = work / f"{arm}-probe-{n}.log"
            require(run["log"] == log.name, "wrong probe log")
            guards.check_artifacts({"stderr": log}, run)
            logs[n][arm] = log.read_bytes()
            if expected is not None:
                require(run.get("stdout") == expected[n].decode("ascii"), f"{arm}/{n}: wrong probe output")
    actual = verify(code, item["sites"], logs)
    require(json.loads(json.dumps(actual)) == item["probe_checks"], "counter summary mismatch")


def verify_output(row, expected, label):
    require(isinstance(row, dict) and row.keys() == {"returncode", "stdout", "stderr"}
            and type(row["returncode"]) is int and isinstance(row["stdout"], str)
            and isinstance(row["stderr"], str), f"{label}: invalid output receipt")
    result = subprocess.CompletedProcess(label, row["returncode"],
                                         row["stdout"].encode("ascii"), row["stderr"].encode("ascii"))
    try:
        guards.checked_output(result, expected, native=True)
    except RuntimeError as exc:
        raise ValueError(str(exc)) from exc


def verify_spectralnorm(work, item, code, expected, revision, name):
    small, large = expected
    checks = item.get("checks", {})
    require(checks.keys() == code.keys(), "missing or extra output check arms")
    for arm, outputs in checks.items():
        require(outputs.keys() == {"small", "forced_small", "large"}, f"{arm}: wrong pre-timing checks")
        for label, n in (("small", small), ("forced_small", small), ("large", large)):
            verify_output(outputs[label], expected[n], f"{arm}/{label}/{n}")

    blocker = guards.NO_SITES
    if item["sites"]:
        try:
            verify_logs(work, item, code, expected, guards.verify_decode_probes, expected=expected)
        except guards.InactiveSpeculation as exc:
            blocker = str(exc)
        else:
            blocker = None
    if blocker:
        forbidden = {"wins", "median_ms", "probe_checks", "loads", "timed_outputs"}
        if not item["sites"]:
            forbidden.add("probes")
        require(item.get("blocker") == blocker and item["samples"] == [] and not forbidden & item.keys(),
                "invalid unscored Spectralnorm capture")
        return

    require("blocker" not in item, "qualified Spectralnorm capture has a blocker")
    verify_samples(item, revision, name, tuple(code))
    outputs = item.get("timed_outputs", [])
    require(len(outputs) == len(item["samples"]), "missing or extra timed output")
    for row, output in zip(item["samples"], outputs):
        verify_output(output, expected[large], f"{row['arm']}/{row['block']}/{large}")
    loads = item.get("loads", [])
    require(len(loads) == len(item["samples"]) // 2, "missing or extra load snapshots")
    for index, block in enumerate(loads, start=1):
        require(block.keys() == {"block", "load_before", "load_after"} and block["block"] == index,
                f"wrong load block {index}")
        for field in ("load_before", "load_after"):
            values = block[field]
            require(isinstance(values, list) and len(values) == 3 and
                    all(type(v) in (int, float) and math.isfinite(v) and v >= 0 for v in values),
                    f"invalid {field} at block {index}")


def validate(root, mode, *, spectralnorm=False):
    require(not spectralnorm or mode == "decode", "--spectralnorm requires decode mode")
    arms, compare, verify = MODES[mode]
    report = json.loads((root / "results.json").read_text())
    require(report.get("experiment") == ("spectralnorm" if spectralnorm else None), "wrong experiment")
    rev = report["revision"]
    version = report["compiler"].split("-")[-1]
    require(re.fullmatch("[0-9a-f]{40}", rev) and len(version) >= 7 and rev.startswith(version)
            and guards.git("rev-parse", "--verify", rev + "^{commit}").decode().strip() == rev,
            "unknown build revision")
    module = guards.prefix.MODULE if mode == "prefix" else None
    require(report["replaced_module"] == module
            and report["previous_emitter"] == (guards.prefix.BASE if module else rev), "wrong control")
    workloads = guards.SPECTRALNORM if spectralnorm else guards.SIZES
    require(report["workloads"].keys() == workloads.keys(), "missing or extra workload")
    out = io.StringIO()
    writer = csv.DictWriter(out, fieldnames=FIELDS, lineterminator="\n")
    writer.writeheader()
    for name, sizes in workloads.items():
        work = root / name
        item = report["workloads"][name]
        expected = {n: path.read_bytes() for n, path in guards.expected_paths(name).items()}
        require(item["expected"] == {str(n): guards.sha256(output) for n, output in expected.items()}
                and item["source"] == guards.digest(guards.GAME / (name + ".ben")),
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
        if spectralnorm:
            verify_spectralnorm(work, item, code, expected, rev, name)
        else:
            if sites:
                verify_logs(work, item, code, sizes, verify)
            verify_samples(item, rev, name, arms)
        writer.writerows(item["samples"])
    require(spectralnorm or any(item["sites"] for item in report["workloads"].values()), "no qualified samples")
    data = out.getvalue().encode()
    require(data == (root / "timings.csv").read_bytes(), "timings.csv differs from verified samples")
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=MODES)
    parser.add_argument("capture", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--spectralnorm", action="store_true", help="replay only a standalone Spectralnorm capture")
    args = parser.parse_args()
    if args.spectralnorm and args.mode != "decode":
        parser.error("--spectralnorm requires decode mode")
    data = validate(args.capture, args.mode, spectralnorm=args.spectralnorm)
    with args.output.open("xb") as stream:
        stream.write(data)
    print("Verified", data.count(b"\n") - 1, "launches:", guards.sha256(data))
