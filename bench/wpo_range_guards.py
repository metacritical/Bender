"""AI-authored paired control for the speculative integer conversion fix."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import statistics
import subprocess
import time

from wpo_spec_layout import FORCED, GAME, ROOT, SIZES, checked_output


BASE = "59b11d6718a9ba1be0d276eb8cb99cca72d8b820"
MASK = "b55be46cc8d9aeca2a616ef03cd65dde5fa457ad"
EMITTER = "tools/native-loop-strip.ben"
INTEGER = "tools/native-loop-strip-int.ben"
CLI = ROOT / "build/bender"
HELPER = re.compile(rb"^#ifndef NXLS_SPEC_INTEGRAL\n.*?^#endif\n", re.M | re.S)
GUARD = re.compile(rb"!nxls_spec_integral_\((nxls_d\d+_)\) \|\| (?=!nxls_inrange_\(\1,)")
DECODE = re.compile(rb"^#ifndef NXLS_RANGE_DECODE\n.*?^#endif\n", re.M | re.S)
RANGE = re.compile(rb"!nxls_spec_integral_\((nxls_d\d+_)\) \|\| !nxls_inrange_\(\1, "
                   rb"(-?\d+)\.0, (-?\d+)\.0, ([01]), &\1l\)")
PROBE = re.compile(rb"^loop-strip-spec-probe (\S+) active=(\d+) range-refused=(\d+) generic-active=(\d+)$", re.M)


def git(*args):
    return subprocess.check_output(["git", "-C", ROOT, *args])


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def compare(before, after):
    """Only the integral test and its helper may change in generated C."""
    clean, sites = GUARD.subn(b"", after)
    if (b"/* array induction index */" in after or sites != after.count(b"!nxls_inrange_(")
            or HELPER.sub(b"", clean) != HELPER.sub(b"", before)):
        raise ValueError("unexpected difference outside speculative range guards")
    return sites


def compare_helpers(before, after):
    """Require identical code outside the binary64 classifier."""
    old, new = HELPER.findall(before), HELPER.findall(after)
    if not old and not new and before == after and b"!nxls_inrange_(" not in after:
        return 0
    sites = len(GUARD.findall(after))
    if (not old or len(old) != len(new) or len(set(old)) != 1 or len(set(new)) != 1
            or old == new or before.replace(old[0], new[0]) != after
            or b"/* array induction index */" in after or sites != after.count(b"!nxls_inrange_(")):
        raise ValueError("expected only a change to the integral helper")
    return sites


def compare_decoders(before, after):
    """Reconstruct each expected guard including its endpoints, zero policy and destination."""
    helpers = DECODE.findall(after)
    if not helpers and before == after and b"!nxls_inrange_(" not in before:
        return 0
    expected, sites = RANGE.subn(rb"!nxls_decode_(\1, \2, \3, \4, \2.0, &\1l)", before)
    if (not helpers or len(set(helpers)) != 1 or sites != before.count(b"!nxls_inrange_(")
            or len(helpers) != len(HELPER.findall(before)) or b"/* array induction index */" in before
            or HELPER.sub(lambda m: m[0] + helpers[0], expected) != after):
        raise ValueError("expected only the decoded range checks and support helper")
    return sites


def probe(work, arm, n, expected, env):
    """Relink the exact timed sources with counters, outside timing."""
    exe = work / (arm + "-probe")
    command = [os.environ.get("CC", "cc"), "-O3", "-fwrapv", "-fno-math-errno",
               "-fno-trapping-math", "-ffp-contract=off", "-DBENDER_AOT_NATIVE_INIT",
               "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-DBENDER_NATIVE_TELEMETRY=0",
               "-I", ROOT / "build", "-I", ROOT / "src/include", work / (arm + ".c"),
               work / (arm + "-native/native.c"), ROOT / "build/libbender.a",
               *shlex.split(env.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl")), "-o", exe]
    subprocess.run(command, cwd=work, env=env, check=True, timeout=240)
    result = subprocess.run([exe, str(n)], cwd=work, env=env, capture_output=True, timeout=120, check=True)
    (work / (arm + "-probe.log")).write_bytes(result.stderr)
    rows = PROBE.findall(result.stderr)
    counts = {tag.decode(): list(map(int, values)) for tag, *values in rows}
    if (result.stdout != expected or len(counts) != len(rows)
            or not any(row[0] for row in counts.values())):
        raise ValueError(f"missing speculative execution or wrong result for {exe}")
    return dict(command=list(map(str, command)), binary=digest(exe), counts=counts)


def run(out, name, env, revision, arms, comparator):
    source = GAME / (name + ".ben")
    small, large = SIZES[name]
    expected = {small: GAME / f"expected/{name}.{small}.out",
                large: GAME / f"expected/perf/{name}.{large}.out"}
    work = out / name
    work.mkdir()
    report = dict(source=digest(source), expected={n: digest(p) for n, p in expected.items()},
                  builds={}, samples=[])

    def launch(arm, n, extra=None):
        start = time.perf_counter_ns()
        result = subprocess.run([work / arm, str(n)], cwd=work, capture_output=True,
                                env={**env, **(extra or {})}, timeout=120)
        elapsed = time.perf_counter_ns() - start
        checked_output(result, expected[n].read_bytes(), native=True)
        return elapsed

    code = {}
    for arm in arms:
        root = out / arm
        command = [CLI, "build", source, "--wpo", "--no-incremental", "--no-jit",
                   "--no-pgo", "-o", work / arm]
        settings = dict(BENDER_TOOLS=str(root / "tools"), XDG_CACHE_HOME=str(root / "cache"))
        if comparator is compare_decoders:
            settings["BENDER_WPO_RANGE_DECODE"] = str(int(arm == "decode"))
        with (work / (arm + ".log")).open("xb") as log:
            subprocess.run(command, env={**env, **settings}, cwd=work, stdout=log,
                           stderr=subprocess.STDOUT, check=True, timeout=240)
        native = work / (arm + "-native") / "native.c"
        code[arm] = native.read_bytes()
        report["builds"][arm] = dict(binary=digest(work / arm), native=digest(native),
                                      emitter=digest(root / EMITTER), integer=digest(root / INTEGER),
                                      command=list(map(str, command)), settings=settings)
        launch(arm, small)
        launch(arm, small, FORCED)
        launch(arm, large)
    sites = report["sites"] = comparator(*(code[a] for a in arms))
    if not sites:
        print(name, "no speculative range sites; unscored", flush=True)
        return report
    if comparator is compare_decoders:
        probes = {a: probe(work, a, small, expected[small].read_bytes(), env) for a in arms}
        if probes[arms[0]]["counts"] != probes[arms[1]]["counts"]:
            raise ValueError(f"speculation or fallback counts diverged: {probes}")
        report["probes"] = probes
    for block in range(12):
        for pos, arm in enumerate(arms if block % 2 == 0 else arms[::-1]):
            report["samples"].append(dict(revision=revision, workload=name, n=large, sites=sites,
                                          block=block + 1, position=pos + 1, arm=arm,
                                          elapsed_ms=launch(arm, large) / 1e6))
    samples = [[s["elapsed_ms"] for s in report["samples"] if s["arm"] == a] for a in arms]
    report["wins"] = sum(b < a for a, b in zip(*samples))
    report["median_ms"] = dict(zip(arms, map(statistics.median, samples)))
    print(name, sites, report["median_ms"], arms[1], "wins", report["wins"], flush=True)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--shift", action="store_true", help="compare FP-safe mask and shift guards")
    modes.add_argument("--decode", action="store_true", help="compare shift checks with direct integer decoding")
    args = parser.parse_args()
    out = args.out.resolve()
    revision = git("rev-parse", "HEAD").decode().strip()
    version = subprocess.check_output([CLI, "-v"], text=True).strip()
    if (git("status", "--porcelain") or not revision.startswith(version.split("-")[-1])
            or out == ROOT or ROOT in out.parents):
        parser.error("requires a matching clean build and fresh external directory")
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
               BENDER_PATH=str(ROOT / "lib"), LC_ALL="C")
    arms = ("mask", "shift") if args.shift else ("previous", "corrected")
    if args.decode:
        arms = ("shift", "decode")
    for arm in arms:
        root = out / arm
        shutil.copytree(ROOT / "tools", root / "tools")
        for sub in ("build", "lib", "src"):
            (root / sub).symlink_to(ROOT / sub, target_is_directory=True)
        (root / "cache").mkdir()
    base, module = (MASK, INTEGER) if args.shift else (BASE, EMITTER)
    comparator = compare_helpers if args.shift else compare
    if args.decode:
        base, module, comparator = revision, None, compare_decoders
    else:
        (out / arms[0] / module).write_bytes(git("show", base + ":" + module))
    report = dict(revision=revision, previous_emitter=base, replaced_module=module, compiler=version,
                  cli=digest(CLI), library=digest(ROOT / "build/libbender.a"), workloads={})
    for name in SIZES:
        report["workloads"][name] = run(out, name, env, revision, arms, comparator)
    if digest(CLI) != report["cli"] or digest(ROOT / "build/libbender.a") != report["library"]:
        raise ValueError("runtime changed during comparison")
    rows = [s for item in report["workloads"].values() for s in item["samples"]]
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    if not rows:
        raise ValueError("no comparison exercised a changed emitter site")
    with (out / "timings.csv").open("x", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


if __name__ == "__main__":
    main()
