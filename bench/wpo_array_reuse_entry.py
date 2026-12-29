"""AI-authored evidence checks for canonical N-body's paired array reuse guards."""

import hashlib
import re

from wpo_spec_layout import GAME, SIZES as GAME_SIZES, WPO


ARMS = ("wpo", "off", "on", "c")
OPTIMIZED = ("off", "on")
BUILDS = (*ARMS, "off-probe", "on-probe")
SIZES = GAME_SIZES["nbody"]
PROBE = "ordinary array reuses"
READ_MARKER = b"/* array read reuse */"
ENTRY_MARKER = b"/* array reuse entry guard */"
RANGE_CHECK = b"nxls_array_ranges_disjoint_("


def build_settings(arm):
    mode, _, probe = arm.partition("-")
    if mode == "c":
        return {}
    settings = {"BENDER_WPO_ARRAY_REUSE": str(int(mode in OPTIMIZED)),
                "BENDER_WPO_ARRAY_REUSE_ENTRY": str(int(mode == "on"))}
    if probe:
        settings.update(WPO, BENDER_WPO_SPEC="1", BENDER_WPO_PGO="1")
    return settings


def source_path(arm):
    return GAME / ("ports/c/nbody.c" if arm == "c" else "nbody.ben")


def expected_outputs():
    return dict(zip(SIZES, (GAME / "expected/nbody.1000.out",
                            GAME / "expected/perf/nbody.5000000.out")))


def probe_events(log):
    rows = re.findall(rb"^array-reuse: reused=(\d+)$", log, re.M)
    count = sum(map(int, rows))
    if not count or len(rows) != log.count(b"array-reuse:"):
        raise ValueError("missing or malformed array reuse probe events")
    return count


def guard_sites(code, arm):
    reads = re.findall(re.escape(READ_MARKER) +
                       rb"\s*(?:if \(nxls_areuse_ok(\d+)_\) )?"
                       rb"nxls_rv_ = bender_unwrap_number\(nxls_areuse_value(\d+)_\);",
                       code)
    entries = re.findall(re.escape(ENTRY_MARKER) + rb"\s*if \(!\(([^\n]+)\)\) NXLS_BYTES\(\);", code)
    if len(reads) != code.count(READ_MARKER) or len(entries) != code.count(ENTRY_MARKER):
        raise ValueError(f"{arm}: malformed array reuse guards")
    locals_with_range_check = {seed for seed, condition in re.findall(
        rb"const int nxls_areuse_ok(\d+)_ = ([^\n;]+);", code) if RANGE_CHECK in condition}
    if (any(RANGE_CHECK not in condition for condition in entries)
            or any(guard and (guard != seed or guard not in locals_with_range_check) for guard, seed in reads)):
        raise ValueError(f"{arm}: missing array reuse range check")
    per_read = sum(bool(guard) for guard, _ in reads)
    mode = arm.split("-")[0]
    if (bool(reads) != (mode in OPTIMIZED) or bool(entries) != (mode == "on")
            or bool(len(reads) - per_read) != (mode == "on")):
        raise ValueError(f"{arm}: wrong array reuse guard placement")
    return dict(sites=len(reads), entry_sites=len(entries), per_read_sites=per_read)


def check_pair(builds):
    for arm in OPTIMIZED:
        if builds[arm]["native"] != builds[arm + "-probe"]["native"]:
            raise ValueError(f"{arm}: instrumented code differs from timed code")
    if (builds["off"]["sites"] != builds["on"]["sites"]
            or len({builds[arm]["native"] for arm in ("wpo", "off", "on")}) != 3):
        raise ValueError("unmatched array reuse sites or unchanged guards")


def verify_artifacts(work, data):
    def keys(record, expected, label):
        if not isinstance(record, dict) or record.keys() != set(expected):
            raise ValueError(f"unexpected array reuse entry keys: {label}")

    def checked(relative, digest):
        path = work / relative
        if path.is_symlink() or path.parent.is_symlink() or not path.is_file():
            raise ValueError(f"missing or linked array reuse entry artifact: {path}")
        contents = path.read_bytes()
        if hashlib.sha256(contents).hexdigest() != digest:
            raise ValueError(f"changed array reuse entry artifact: {path}")
        return contents

    if (type(data["small"]) is not int or type(data["large"]) is not int
            or (data["small"], data["large"], data["probe"]) != (*SIZES, PROBE)):
        raise ValueError("wrong array reuse entry workload or probe")
    builds = data["builds"]
    keys(builds, BUILDS, "builds")
    for arm in BUILDS:
        info = builds[arm]
        fields = {"source", "binary", "settings", "log"}
        if arm != "c":
            fields.update(("native", "sites", "entry_sites", "per_read_sites"))
        keys(info, fields, f"{arm} build")
        if info["settings"] != build_settings(arm):
            raise ValueError(f"{arm}: wrong array reuse entry settings")
        canonical = source_path(arm)
        if checked(canonical.name, info["source"]) != canonical.read_bytes():
            raise ValueError(f"{arm}: noncanonical array reuse entry source")
        checked(arm, info["binary"])
        checked(arm + ".log", info["log"])
        if arm != "c":
            code = checked(arm + "-native/native.c", info["native"])
            for metric, count in guard_sites(code, arm).items():
                if type(info[metric]) is not int or info[metric] != count:
                    raise ValueError(f"{arm}: array reuse entry site count differs from generated code")
    if len({info["binary"] for info in builds.values()}) != len(BUILDS):
        raise ValueError("expected separate array reuse entry builds")
    check_pair(builds)

    expected = {str(n): path.read_bytes() for n, path in expected_outputs().items()}
    checks = {n: hashlib.sha256(output).hexdigest() for n, output in expected.items()}
    if data["checks"] != checks:
        raise ValueError("noncanonical array reuse entry outputs")
    keys(data["outputs"], BUILDS, "outputs")
    for arm, outputs in data["outputs"].items():
        keys(outputs, expected, f"{arm} outputs")
        for n, digest in outputs.items():
            if checked(f"output-{arm}-{n}.out", digest) != expected[n]:
                raise ValueError(f"{arm}: array reuse entry output differs at N={n}")
    for label in ("events", "probe_logs"):
        keys(data[label], OPTIMIZED, label)
    for arm in OPTIMIZED:
        keys(data["events"][arm], expected, f"{arm} events")
        keys(data["probe_logs"][arm], expected, f"{arm} probe logs")
        for n in expected:
            count = data["events"][arm][n]
            log = checked(f"reuse-{arm}-{n}.log", data["probe_logs"][arm][n])
            if type(count) is not int or count != probe_events(log):
                raise ValueError(f"{arm}: unverified array reuse events at N={n}")
