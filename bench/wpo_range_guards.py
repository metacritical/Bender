"""AI-authored paired controls for speculative integer range guards.

Use --decode --spectralnorm to run only the canonical Spectralnorm port,
checking N=100 and timing N=5500. Replay with wpo_guard_report.py.
"""
import argparse
import csv
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import statistics
import subprocess
import time

from wpo_spec_layout import FORCED, GAME, ROOT, SIZES, checked_output, sha256
import wpo_prefix_guards as prefix


BASE = "59b11d6718a9ba1be0d276eb8cb99cca72d8b820"
MASK = "b55be46cc8d9aeca2a616ef03cd65dde5fa457ad"
EMITTER = "tools/native-loop-strip.ben"
INTEGER = "tools/native-loop-strip-int.ben"
CLI = ROOT / "build/bender"
SPECTRALNORM = {"spectralnorm": (100, 5500)}
TIMING_FIELDS = ("revision", "workload", "n", "sites", "block", "position", "arm", "elapsed_ms")
NO_SITES = "no changed guard sites"
HELPER = re.compile(rb"^#ifndef NXLS_SPEC_INTEGRAL\n.*?^#endif\n", re.M | re.S)
GUARD = re.compile(rb"!nxls_spec_integral_\((nxls_d\d+_)\) \|\| (?=!nxls_inrange_\(\1,)")
DECODE = re.compile(rb"^#ifndef NXLS_RANGE_DECODE\n.*?^#endif\n", re.M | re.S)
RANGE = re.compile(rb"!nxls_spec_integral_\((nxls_d\d+_)\) \|\| !nxls_inrange_\(\1, "
                   rb"(-?\d+)\.0, (-?\d+)\.0, ([01]), &\1l\)")
DECODE_CALL = re.compile(rb"!nxls_decode_\([^)\n]*\)")
STRIP = re.compile(rb"^static __attribute__\(\(noinline\)\) NXLS_STRICT_FP int32_t "
                   rb"(nxls_\w+)\(Bender \*s, [^\n]+\) \{\n(.*?)^#undef NXLS_BYTES\n", re.M | re.S)
PROBE = re.compile(rb"loop-strip-spec-probe (nxls_\w+) active=(\d+) range-refused=(\d+) generic-active=(\d+)")
SPEC_REPORT = re.compile(rb'^  fprintf\(stderr, "loop-strip-spec-probe (nxls_\w+) '
                         rb'active=%lu range-refused=%lu generic-active=%lu\\n", ', re.M)


class InactiveSpeculation(ValueError):
    """The probe rows match, but at least one input did not exercise a changed strip."""


def git(*args):
    return subprocess.check_output(["git", "-C", ROOT, *args])


def digest(path):
    return sha256(path.read_bytes())


def expected_paths(name):
    small, large = SPECTRALNORM[name] if name in SPECTRALNORM else SIZES[name]
    return {small: GAME / f"expected/{name}.{small}.out",
            large: GAME / f"expected/perf/{name}.{large}.out"}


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
    template = re.search(rb"\(def decode-helper\n  ``(.*?\n#endif)``\)",
                         (ROOT / INTEGER).read_bytes(), re.S)
    if template is None:
        raise ValueError("missing decoder helper in the emitter")
    expected_helper = template[1] + b"\n"
    expected, sites = RANGE.subn(rb"!nxls_decode_(\1, \2, \3, \4, \2.0, &\1l)", before)
    if (not helpers or any(helper != expected_helper for helper in helpers)
            or sites != before.count(b"!nxls_inrange_(") or b"!nxls_decode_(" in before
            or len(helpers) != len(HELPER.findall(before)) or b"/* array induction index */" in before
            or HELPER.sub(lambda m: m[0] + expected_helper, expected) != after):
        raise ValueError("expected only the decoded range checks and support helper")
    return sites


def guard_functions(code, guard, sites):
    """Attribute matched guards to the exact strip and its emitted counter."""
    functions = {}
    for strip in STRIP.finditer(code):
        function, body = strip.groups()
        matches = list(guard.finditer(body))
        if not matches:
            continue
        # The checked twin has the same guards and shares the base strip counter.
        tag = function.removesuffix(b"_c")
        counter = b") {\n#ifdef BENDER_NATIVE_LOOP_STRIP_PROBE\n" + tag + b"_spec_probe_[1]++;\n#endif\n"
        if function in functions or any(body[m.start()-4:m.start()] != b"if ("
                                        or not body.startswith(counter, m.end()) for m in matches):
            raise ValueError(f"wrong guard counter in {function.decode()}")
        functions[function] = len(matches)
    if sum(functions.values()) != sites:
        raise ValueError("could not attribute every changed range guard to its strip")
    return functions


def spec_counts(stderr, symbols, label):
    counts = {}
    for line in stderr.splitlines():
        if not line.startswith(b"loop-strip-spec-probe"):
            continue
        row = PROBE.fullmatch(line)
        if row is None or row[1] in counts:
            raise ValueError(f"{label}: malformed or duplicate speculation counter: {line!r}")
        counts[row[1]] = list(map(int, row.groups()[1:]))
    if counts.keys() != symbols:
        raise ValueError(f"{label}: missing or unexpected speculation counters")
    return counts


def verify_decode_probes(code, sites, diagnostics):
    before, after = code
    functions = guard_functions(code[before], RANGE, sites)
    if guard_functions(code[after], DECODE_CALL, sites) != functions:
        raise ValueError("changed range guard functions differ between arms")
    targets = {f.removesuffix(b"_c") for f in functions}
    counts = matching_activity(code, targets, diagnostics)
    return dict(guard_functions={f.decode(): count for f, count in functions.items()}, counts=counts)


def matching_activity(code, targets, diagnostics):
    before, after = code
    symbols = {arm: set(SPEC_REPORT.findall(source)) for arm, source in code.items()}
    if any(not targets <= tags for tags in symbols.values()):
        raise ValueError("changed range guard is missing its speculation reporter")
    counts = {}
    inactive = []
    for n, runs in diagnostics.items():
        rows = {arm: spec_counts(runs[arm], tags, f"{arm}/{n}") for arm, tags in symbols.items()}
        if rows[before] != rows[after]:
            raise ValueError(f"N={n}: speculation or fallback counts diverged: {rows}")
        if not any(rows[before][tag][0] > 0 for tag in targets):
            inactive.append(f"N={n}: no active speculation in a strip with changed range guards")
        counts[n] = {arm: {tag.decode(): row for tag, row in records.items()}
                      for arm, records in rows.items()}
    if inactive:
        raise InactiveSpeculation("; ".join(inactive))
    return counts


def verify_prefix_probes(code, sites, diagnostics):
    targets = {tag for _, tag in prefix.GUARD.findall(next(iter(code.values())))}
    counts = matching_activity(code, targets, diagnostics)
    return dict(speculation=counts, **prefix.verify_probes(code, sites, diagnostics, counts))


def artifacts(work, arm):
    return dict(binary=work / arm, launcher=work / (arm + ".c"),
                native=work / (arm + "-native/native.c"))


def check_artifacts(paths, receipt):
    for key, path in paths.items():
        if path.is_symlink() or digest(path) != receipt[key]:
            raise ValueError(f"build artifact changed: {path}")


def probe(work, arm, expected, env, build, *, retain_stdout=False):
    """Relink and run the exact timed sources, adding only probe diagnostics."""
    paths = artifacts(work, arm)
    check_artifacts(paths, build)
    exe = work / (arm + "-probe")
    if exe.exists() or exe.is_symlink():
        raise ValueError(f"probe executable already exists: {exe}")
    command = [env.get("CC", "cc"), "-O3", "-fwrapv", "-fno-math-errno",
               "-fno-trapping-math", "-ffp-contract=off", "-w", "-DBENDER_AOT_NATIVE_INIT",
               "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-DBENDER_NATIVE_TELEMETRY=0",
               "-I", ROOT / "build", "-I", ROOT / "src/include", paths["launcher"],
               paths["native"], ROOT / "build/libbender.a",
               *shlex.split(env.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl")), "-o", exe]
    subprocess.run(command, cwd=work, env=env, check=True, timeout=240)
    check_artifacts(paths, build)
    binary = digest(exe)
    if exe.is_symlink() or binary == build["binary"]:
        raise ValueError(f"probe executable was substituted: {exe}")
    diagnostics = {}
    receipt = dict(command=list(map(str, command)), binary=binary, runs={})
    for n, output in expected.items():
        result = subprocess.run([exe, str(n)], cwd=work, env=env, capture_output=True, timeout=120)
        log = work / f"{arm}-probe-{n}.log"
        log.write_bytes(result.stderr)
        result.check_returncode()
        if result.stdout != output:
            raise ValueError(f"{exe}, N={n}: unexpected result; see {log}")
        check_artifacts({"binary": exe}, receipt)
        diagnostics[n] = result.stderr
        receipt["runs"][n] = dict(log=log.name, stderr=sha256(result.stderr))
        if retain_stdout:
            receipt["runs"][n]["stdout"] = result.stdout.decode("ascii")
    return receipt, diagnostics


def run(out, name, env, revision, arms, comparator, *, arm_settings=None, verify_probes=None):
    """Optionally validate both relinks before timing via verify_probes(code, sites, diagnostics)."""
    spectralnorm = name in SPECTRALNORM
    if spectralnorm and (comparator is not compare_decoders or verify_probes is not verify_decode_probes):
        raise ValueError("Spectralnorm requires the decoder comparison and probe verification")
    source = GAME / (name + ".ben")
    expected = {n: path.read_bytes() for n, path in expected_paths(name).items()}
    small, large = expected
    work = out / name
    work.mkdir()
    report = dict(source=digest(source), expected={n: sha256(output) for n, output in expected.items()},
                  builds={}, samples=[])
    if spectralnorm:
        report["checks"] = {}

    def launch(arm, n, extra=None):
        start = time.perf_counter_ns()
        result = subprocess.run([work / arm, str(n)], cwd=work, capture_output=True,
                                env={**env, **(extra or {})}, timeout=120)
        elapsed = time.perf_counter_ns() - start
        checked_output(result, expected[n], native=True)
        receipt = None
        if spectralnorm:
            receipt = dict(returncode=result.returncode, stdout=result.stdout.decode("ascii"),
                           stderr=result.stderr.decode("ascii"))
        return elapsed, receipt

    code = {}
    for arm in arms:
        root = out / arm
        tools = dict(emitter=root / EMITTER, integer=root / INTEGER)
        if comparator is prefix.compare_prefixes:
            tools["bounds"] = root / prefix.MODULE
        tool_digests = {key: digest(path) for key, path in tools.items()}
        command = [CLI, "build", source, "--wpo", "--no-incremental", "--no-jit",
                   "--no-pgo", "-o", work / arm]
        settings = dict(BENDER_TOOLS=str(root / "tools"), XDG_CACHE_HOME=str(root / "cache"))
        settings.update((arm_settings or {}).get(arm, {}))
        with (work / (arm + ".log")).open("xb") as log:
            subprocess.run(command, env={**env, **settings}, cwd=work, stdout=log,
                           stderr=subprocess.STDOUT, check=True, timeout=240)
        check_artifacts(tools, tool_digests)
        paths = artifacts(work, arm)
        code[arm] = paths["native"].read_bytes()
        report["builds"][arm] = dict(binary=digest(paths["binary"]), native=sha256(code[arm]),
                                     launcher=digest(paths["launcher"]), **tool_digests,
                                     command=list(map(str, command)), settings=settings)
        _, small_check = launch(arm, small)
        _, forced_check = launch(arm, small, FORCED)
        _, large_check = launch(arm, large)
        if spectralnorm:
            report["checks"][arm] = dict(small=small_check, forced_small=forced_check, large=large_check)
    sites = report["sites"] = comparator(*(code[a] for a in arms))
    blocker = NO_SITES if not sites else None
    if sites and verify_probes is not None:
        report["probes"] = {}
        diagnostics = {n: {} for n in expected}
        for arm in arms:
            report["probes"][arm], stderr = probe(work, arm, expected, env, report["builds"][arm],
                                                   retain_stdout=spectralnorm)
            for n, data in stderr.items():
                diagnostics[n][arm] = data
        try:
            report["probe_checks"] = verify_probes(code, sites, diagnostics)
        except InactiveSpeculation as exc:
            if not spectralnorm:
                raise
            blocker = str(exc)
    for arm, build in report["builds"].items():
        check_artifacts(artifacts(work, arm), build)
    if blocker:
        if spectralnorm:
            report["blocker"] = blocker
        print(name, f"{blocker}; unscored", flush=True)
        return report
    if spectralnorm:
        report["loads"] = []
        report["timed_outputs"] = []
    for block in range(12):
        if spectralnorm:
            load = dict(block=block + 1, load_before=os.getloadavg())
        for pos, arm in enumerate(arms if block % 2 == 0 else arms[::-1]):
            elapsed, receipt = launch(arm, large)
            report["samples"].append(dict(revision=revision, workload=name, n=large, sites=sites,
                                          block=block + 1, position=pos + 1, arm=arm,
                                          elapsed_ms=elapsed / 1e6))
            if spectralnorm:
                report["timed_outputs"].append(receipt)
        if spectralnorm:
            report["loads"].append(dict(load, load_after=os.getloadavg()))
    for arm, build in report["builds"].items():
        check_artifacts(artifacts(work, arm), build)
    samples = [[s["elapsed_ms"] for s in report["samples"] if s["arm"] == a] for a in arms]
    report["wins"] = sum(b < a for a, b in zip(*samples))
    report["median_ms"] = dict(zip(arms, map(statistics.median, samples)))
    print(name, sites, report["median_ms"], arms[1], "wins", report["wins"], flush=True)
    return report


def benchmark_env(environ):
    env = {k: v for k, v in environ.items()
           if k == "WPO_MACHINE_CLIBS" or not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
               BENDER_PATH=str(ROOT / "lib"), LC_ALL="C")
    return env


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--shift", action="store_true", help="compare FP-safe mask and shift guards")
    modes.add_argument("--decode", action="store_true", help="compare shift checks with direct integer decoding")
    modes.add_argument("--prefix", action="store_true", help="compare speculative array prefix tests")
    parser.add_argument("--spectralnorm", action="store_true",
                        help="with --decode, run only canonical Spectralnorm (check 100, time 5500)")
    args = parser.parse_args()
    if args.spectralnorm and not args.decode:
        parser.error("--spectralnorm requires --decode")
    out = args.out.resolve()
    revision = git("rev-parse", "HEAD").decode().strip()
    version = subprocess.check_output([CLI, "-v"], text=True).strip()
    if (git("status", "--porcelain") or not revision.startswith(version.split("-")[-1])
            or out == ROOT or ROOT in out.parents):
        parser.error("requires a matching clean build and fresh external directory")
    out.mkdir(parents=True)
    env = benchmark_env(os.environ)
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
    options = {}
    if args.decode:
        base, module, comparator = revision, None, compare_decoders
        options = dict(arm_settings={arm: {"BENDER_WPO_RANGE_DECODE": str(int(arm == "decode"))}
                                     for arm in arms},
                       verify_probes=verify_decode_probes)
    else:
        if args.prefix:
            base, module, comparator = prefix.BASE, prefix.MODULE, prefix.compare_prefixes
            options = dict(verify_probes=verify_prefix_probes)
        (out / arms[0] / module).write_bytes(git("show", base + ":" + module))
    report = dict(revision=revision, previous_emitter=base, replaced_module=module, compiler=version,
                  cli=digest(CLI), library=digest(ROOT / "build/libbender.a"), workloads={})
    if args.spectralnorm:
        report["experiment"] = "spectralnorm"
    for name in (SPECTRALNORM if args.spectralnorm else SIZES):
        report["workloads"][name] = run(out, name, env, revision, arms, comparator, **options)
    if digest(CLI) != report["cli"] or digest(ROOT / "build/libbender.a") != report["library"]:
        raise ValueError("runtime changed during comparison")
    rows = [s for item in report["workloads"].values() for s in item["samples"]]
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    if not rows and not args.spectralnorm:
        raise ValueError("no comparison exercised a changed emitter site")
    with (out / "timings.csv").open("x", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=TIMING_FIELDS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


if __name__ == "__main__":
    main()
