"""AI-authored benchmark and offline evidence checks for ordinary Fannkuch array transfer."""

import math
import os
from pathlib import PurePosixPath
import re
import shutil
import statistics
import subprocess
import sys
import time

from wpo_spec_layout import C_FLAGS, GAME, REGISTRATION, ROOT, SIZES as GAME_SIZES, WPO, sha256


ARMS = ("native", "off", "on", "c")
PROBES = ("off-probe", "on-probe")
BUILDS = (*ARMS, *PROBES)
SIZES = GAME_SIZES["fannkuch"]
TOOLCHAIN = ("bender", "libbender.a", "bender.h")
SWITCH = "BENDER_WPO_ARRAY_TRANSFER"
PROBE_FLAG = "-DBENDER_WPO_ARRAY_TRANSFER_PROBE"
MARKER = b"/* WPO array transfer */"
COPIED = re.compile(rb"array-transfer: copied=([1-9][0-9]*)\n")
EXPECTED = (GAME / "expected/fannkuch.7.out", GAME / "expected/perf/fannkuch.10.out")


def toolchain_hashes():
    return {name: sha256((ROOT / "build" / name).read_bytes()) for name in TOOLCHAIN}


def source_path(arm):
    return GAME / ("ports/c/fannkuch.c" if arm == "c" else "fannkuch.ben")


def build_settings(arm):
    if arm == "c":
        return {}
    # Equivalent pass settings to `bender build --[no-]wpo --no-pgo --no-incremental`.
    # Use the same direct AOT command in each pair so only the probe define differs.
    wpo = str(int(arm != "native"))
    settings = dict.fromkeys((*WPO, "BENDER_WPO_SPEC", "BENDER_WPO_PGO"), wpo)
    settings.update(BENDER_WPO_BUDGET="64", BENDER_WPO_INCREMENTAL="0")
    settings[SWITCH] = str(int(arm in ("on", "on-probe")))
    return settings


def build_command(arm, bender, cc):
    src = source_path(arm).name
    if arm == "c":
        return [cc, *C_FLAGS, src, "-o", arm, "-lm"]
    argv = [bender, "--aot", src, "--native", "--no-jit", "--no-auto-pgo", "-o", arm]
    if arm in PROBES:
        argv.extend(("--ldflags", PROBE_FLAG))
    return argv


def sites(code, arm):
    count = code.count(MARKER)
    if bool(count) != (arm in ("on", "on-probe")):
        raise ValueError(f"{arm}: unexpected array transfer emission ({count} sites)")
    return count


def check_pair(code, builds):
    for arm in ("off", "on"):
        if code[arm] != code[f"{arm}-probe"]:
            raise ValueError(f"{arm}: instrumented code differs from timed code")
    on = builds["on"]["binary"]
    probe = builds["on-probe"]["binary"]
    if on == probe or any(builds[arm]["binary"] in (on, probe) for arm in ("native", "off", "off-probe", "c")):
        raise ValueError("expected distinct transfer and positive probe binaries")


def probe_events(stderr, arm, n, site_count):
    lines = stderr.splitlines(keepends=True)
    if lines and re.fullmatch(REGISTRATION, lines[0]):
        lines.pop(0)
    counts = [COPIED.fullmatch(line) for line in lines]
    if len(counts) > site_count or any(match is None for match in counts):
        raise ValueError(f"{arm}: unexpected array transfer probe stderr at N={n}")
    copied = sum(int(match[1]) for match in counts)
    expected = math.factorial(n) * n if arm == "on-probe" else 0
    if copied != expected:
        raise ValueError(f"{arm}: copied {copied} elements at N={n}; expected {expected}")
    return copied


def block_orders():
    """Visit every position twice per arm at each size; reverse size order in alternate blocks."""
    for i in range(len(ARMS)):
        order = [ARMS[(i + j) % len(ARMS)] for j in (0, 1, 3, 2)]
        yield [(n, arm) for n in SIZES for arm in order]
        yield [(n, arm) for n in reversed(SIZES) for arm in reversed(order)]


def panel_blocks(blocks, n):
    return [{run["arm"]: run["elapsed_ms"] for run in block if run["n"] == n} for block in blocks]


def timings(blocks):
    if not blocks:
        return {}, {}
    medians, wins = {}, {}
    for n in SIZES:
        rows = panel_blocks(blocks, n)
        medians[str(n)] = {arm: statistics.median(row[arm] for row in rows) for arm in ARMS}
        wins[str(n)] = sum(row["on"] < row["off"] for row in rows)
    return medians, wins


def run_stem(arm, n, block):
    prefix = f"block-{block}" if block else "check"
    return f"{prefix}-{arm}-{n}"


def measure(work, verify, bender, cc):
    work.mkdir()
    for arm in ("native", "c"):
        path = source_path(arm)
        shutil.copyfile(path, work / path.name)
    expected = {n: path.read_bytes() for n, path in zip(SIZES, EXPECTED)}
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(LC_ALL="C", CC=cc, BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"),
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_JIT="off", BENDER_NUM_THREADS="1",
               XDG_CACHE_HOME=str(work / "cache"))
    (work / "cache").mkdir()

    code, builds = {}, {}
    for arm in BUILDS:
        argv = build_command(arm, bender, cc)
        settings = build_settings(arm)
        result = subprocess.run(argv, env={**env, **settings}, cwd=work, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=240)
        log = result.stdout + result.stderr
        (work / f"{arm}.log").write_bytes(log)
        result.check_returncode()
        builds[arm] = dict(argv=argv, settings=settings, log=sha256(log),
                           source=sha256((work / source_path(arm).name).read_bytes()),
                           binary=sha256((work / arm).read_bytes()))
        if arm != "c":
            code[arm] = (work / f"{arm}-native/native.c").read_bytes()
            builds[arm].update(native=sha256(code[arm]), sites=sites(code[arm], arm))
    check_pair(code, builds)

    def launch(n, arm, block=None):
        argv = [f"./{arm}", str(n)]
        start = time.perf_counter_ns()
        result = subprocess.run(argv, env=env, cwd=work, stdin=subprocess.DEVNULL, capture_output=True, timeout=240)
        elapsed = (time.perf_counter_ns() - start) / 1e6
        stem = run_stem(arm, n, block)
        (work / f"{stem}.out").write_bytes(result.stdout)
        (work / f"{stem}.err").write_bytes(result.stderr)
        run = dict(arm=arm, n=n, argv=argv, exit=result.returncode, binary=builds[arm]["binary"],
                   stdout=sha256(result.stdout), stderr=sha256(result.stderr))
        copied = check_output(result.stdout, result.stderr, result.returncode, arm, n, expected[n], builds[arm])
        if arm in PROBES:
            run["copied"] = copied
        if block:
            run["elapsed_ms"] = elapsed
        return run

    probes = [launch(n, arm) for n in SIZES for arm in PROBES]
    checks = [launch(n, arm) for n in SIZES for arm in ARMS] if verify else []
    blocks = [] if verify else [[launch(n, arm, i) for n, arm in order]
                                for i, order in enumerate(block_orders(), 1)]
    medians, wins = timings(blocks)
    print("array-transfer-fannkuch copied", [(r["arm"], r["n"], r["copied"]) for r in probes],
          "median ms", medians, "wins", wins, flush=True)
    return dict(builds=builds, probes=probes, checks=checks, blocks=blocks, median_ms=medians, wins=wins)


def exact_keys(record, keys, label):
    if not isinstance(record, dict) or record.keys() != set(keys):
        raise ValueError(f"unexpected array transfer keys: {label}")


def check_output(stdout, stderr, exit_code, arm, n, expected, build):
    if type(exit_code) is not int or exit_code != 0 or stdout != expected:
        raise ValueError(f"{arm}: array transfer execution or output mismatch at N={n}")
    if arm in PROBES:
        return probe_events(stderr, arm, n, build["sites"])
    if stderr and not (arm != "c" and re.fullmatch(REGISTRATION, stderr)):
        raise ValueError(f"{arm}: unexpected stderr at N={n}")
    return None


def verify_artifacts(work, data, bender, cc):
    """Validate a measured run using only its retained files and the canonical inputs."""
    def checked(relative, digest):
        path = work / relative
        if path.is_symlink() or path.parent.is_symlink() or not path.is_file():
            raise ValueError(f"missing or linked array transfer artifact: {path}")
        contents = path.read_bytes()
        if sha256(contents) != digest:
            raise ValueError(f"changed array transfer artifact: {path}")
        return contents

    if work.is_symlink() or work.parent.is_symlink():
        raise ValueError("linked array transfer workload directory")
    # Compiler paths refer to the original POSIX capture, regardless of the verification host.
    if (not isinstance(bender, str) or not PurePosixPath(bender).is_absolute()
            or PurePosixPath(bender).parts[-2:] != ("build", "bender")
            or not isinstance(cc, str) or not PurePosixPath(cc).is_absolute()):
        raise ValueError("invalid array transfer compiler paths")
    exact_keys(data, {"builds", "probes", "checks", "blocks", "median_ms", "wins"}, "workload")
    builds = data["builds"]
    exact_keys(builds, BUILDS, "builds")
    code = {}
    for arm in BUILDS:
        info = builds[arm]
        fields = {"argv", "settings", "source", "log", "binary"}
        if arm != "c":
            fields.update(("native", "sites"))
        exact_keys(info, fields, f"{arm} build")
        if info["argv"] != build_command(arm, bender, cc) or info["settings"] != build_settings(arm):
            raise ValueError(f"{arm}: wrong array transfer build command or settings")
        canonical = source_path(arm)
        if checked(canonical.name, info["source"]) != canonical.read_bytes():
            raise ValueError(f"{arm}: noncanonical Fannkuch source")
        checked(arm, info["binary"])
        checked(f"{arm}.log", info["log"])
        if arm != "c":
            code[arm] = checked(f"{arm}-native/native.c", info["native"])
            if type(info["sites"]) is not int or info["sites"] != sites(code[arm], arm):
                raise ValueError(f"{arm}: array transfer site count differs from generated code")
    check_pair(code, builds)

    expected = {n: path.read_bytes() for n, path in zip(SIZES, EXPECTED)}

    def check_runs(runs, order, block=None):
        if not isinstance(runs, list) or len(runs) != len(order):
            raise ValueError("incomplete array transfer launch sequence")
        for run, (n, arm) in zip(runs, order):
            fields = {"arm", "n", "argv", "exit", "binary", "stdout", "stderr"}
            if arm in PROBES:
                fields.add("copied")
            if block:
                fields.add("elapsed_ms")
            exact_keys(run, fields, f"{arm}/{n} launch")
            if (type(run["n"]) is not int or run["n"] != n or run["arm"] != arm
                    or run["argv"] != [f"./{arm}", str(n)] or run["binary"] != builds[arm]["binary"]):
                raise ValueError(f"{arm}: unexpected array transfer launch order or binary at N={n}")
            stem = run_stem(arm, n, block)
            stdout = checked(f"{stem}.out", run["stdout"])
            stderr = checked(f"{stem}.err", run["stderr"])
            copied = check_output(stdout, stderr, run["exit"], arm, n, expected[n], builds[arm])
            if arm in PROBES and (type(run["copied"]) is not int or copied != run["copied"]):
                raise ValueError(f"{arm}: unverified array transfer count at N={n}")
            if block and (type(run["elapsed_ms"]) not in (int, float)
                          or not 0 < run["elapsed_ms"] <= sys.float_info.max):
                raise ValueError(f"{arm}: invalid array transfer timing at N={n}")

    check_runs(data["probes"], [(n, arm) for n in SIZES for arm in PROBES])
    blocks = data["blocks"]
    order = list(block_orders())
    if data["checks"] != [] or not isinstance(blocks, list) or len(blocks) != len(order):
        raise ValueError("expected eight measured array transfer blocks")
    for i, (block, launches) in enumerate(zip(blocks, order), 1):
        check_runs(block, launches, i)
    medians, wins = timings(blocks)
    exact_keys(data["median_ms"], medians, "medians")
    exact_keys(data["wins"], wins, "wins")
    for n in medians:
        exact_keys(data["median_ms"][n], ARMS, f"N={n} medians")
        if (type(data["wins"][n]) is not int or data["wins"][n] != wins[n]
                or any(type(ms) not in (int, float) or not 0 < ms <= sys.float_info.max
                       for ms in data["median_ms"][n].values())
                or data["median_ms"][n] != medians[n]):
            raise ValueError(f"N={n}: array transfer timing summary mismatch")
