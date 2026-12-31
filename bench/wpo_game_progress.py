"""Compare one experimental policy across the nine Game inputs used at cfd899cfe.

Unscored fresh-process timings. No peer data, profiles or per-program overrides
are used. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
import csv
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
from statistics import geometric_mean, median
import subprocess
from time import perf_counter_ns

from benchmarksgame.game_fasta_reference import write_verified_stdin


ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "bench/benchmarksgame"
PINS = GAME / "expected/perf"
BENDER = ROOT / "build/bender"
CASES = {"fasta": 700000, "binary-trees": 16, "mandelbrot": 1600,
         "revcomp": None, "k-nucleotide": None, "regex-redux": None,
         "nbody": 5000000, "spectralnorm": 5500, "fannkuch": 10}
EXPERIMENT = dict.fromkeys(("BENDER_WPO_" + name for name in (
    "GLOBAL_ARRAYS", "UNBOXED_LENGTH_I32", "I32_FULL_WRITE", "I32_EXACT",
    "I32_ENTRY", "TABLE_REUSE", "TABLE_HIT", "RANGE_DECODE")), "1")
ARMS = {"native": {}, "wpo": {}, "experimental": EXPERIMENT, "c": {}}
CFLAGS = ["-std=c11", "-O2", "-fno-fast-math", "-ffp-contract=off"]
MARKERS = {"entry": b"/* WPO nonallocating i32 entry */",
           "table": b"/* WPO table hit region */", "decode": b"if (!nxls_decode_("}


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def expected(name):
    pin = PINS / f"{name}.{CASES[name] or 400000}"
    if name in ("fasta", "revcomp"):
        return Path(str(pin) + ".sha256").read_text().strip()
    return digest(Path(str(pin) + ".out"))


def orders():
    # Each arm visits every position twice. Retain all original blocks.
    arms = list(ARMS)
    for sign in (1, -1):
        for i in range(4):
            yield [arms[(i + sign * j) % 4] for j in (0, 1, 3, 2)]


def require(ok, why):
    if not ok:
        raise ValueError(why)


def sources(name):
    return {p.relative_to(ROOT).as_posix(): digest(p) for p in (
        GAME / f"{name}.ben", GAME / f"ports/c/{name}.c", GAME / "ports/c/input.h")}


def command(root, cc, name, arm):
    game = root / GAME.relative_to(ROOT)
    if arm == "c":
        return [cc, *CFLAGS, str(game / f"ports/c/{name}.c"), "-o", arm, "-lm"]
    return [str(root / "build/bender"), "build", str(game / f"{name}.ben"),
            "--no-wpo" if arm == "native" else "--production",
            "--no-jit", "--no-pgo", "--no-incremental", "-o", arm]


def build(work, name, arm, env, root=ROOT):
    args = command(root, env["CC"], name, arm)
    with (work / f"{arm}.log").open("xb") as log:
        subprocess.run(args, cwd=work, env={**env, **ARMS[arm]}, stdout=log,
                       stderr=subprocess.STDOUT, check=True, timeout=300)
    record = dict(argv=args, flags=ARMS[arm], binary=digest(work / arm))
    if arm != "c":
        code = work / f"{arm}-native/native.c"
        record["generated"] = digest(code)
        record["sites"] = sites(code)
    return record


def sites(code):
    data = code.read_bytes()
    return {key: data.count(marker) for key, marker in MARKERS.items()}


def measure(out):
    git = lambda *args: subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()
    revision = git("rev-parse", "HEAD")
    require(not git("status", "--porcelain"), "commit work before measuring")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(CC=shutil.which(os.environ.get("CC", "clang")), LC_ALL="C", BENDER_NO_PROFILE="1",
               BENDER_JIT="off", BENDER_NUM_THREADS="1", BENDER_TOOLS=str(ROOT / "tools"),
               XDG_CACHE_HOME=str(out / "cache"))
    version = subprocess.check_output([BENDER, "-v"], env=env, text=True).strip()
    require(revision[:9] in version, f"stale compiler: {version}")
    out.mkdir(parents=True)
    stdin = out / "input.fa"
    report = dict(revision=revision, version=version, driver=digest(BENDER), host=platform.platform(),
                  cpus=os.cpu_count(), input=write_verified_stdin(stdin),
                  cc=subprocess.check_output([env["CC"], "--version"], text=True),
                  cases={}, status="building")

    def save():
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")

    for name in CASES:
        print("Building", name, flush=True)
        work = out / name
        work.mkdir()
        report["cases"][name] = dict(sources=sources(name), expected=expected(name),
            builds={arm: build(work, name, arm, env) for arm in ARMS}, blocks=[])
        save()
    report["status"] = "timing"
    for name, size in CASES.items():
        case = report["cases"][name]
        for i, order in enumerate([list(ARMS), *orders()], -1):
            block = dict(index=i, order=order, before=os.getloadavg(), runs={})
            for arm in order:
                args = [str(out / name / arm)] + ([str(size)] if size else [])
                with (Path(os.devnull) if size else stdin).open("rb") as stream:
                    start = perf_counter_ns()
                    p = subprocess.run(args, cwd=out / name, env=env, stdin=stream,
                                       capture_output=True, timeout=120, check=True)
                    ns = perf_counter_ns() - start
                actual = sha256(p.stdout).hexdigest()
                require(actual == case["expected"], f"{name}/{arm} output mismatch")
                block["runs"][arm] = dict(ns=ns, stdout=actual, status=p.returncode)
            block["after"] = os.getloadavg()
            case["blocks"].append(block)
            save()
        print(name, summarize(case["blocks"][1:]), flush=True)
    report["status"] = "complete"
    save()


def summarize(blocks):
    return {arm: median(b["runs"][arm]["ns"] for b in blocks) / 1e6 for arm in ARMS}


def verify(out):
    report = json.loads((out / "results.json").read_text())
    require(report["status"] == "complete" and re.fullmatch("[0-9a-f]{40}", report["revision"])
            and report["revision"][:9] in report["version"]
            and re.fullmatch("[0-9a-f]{64}", report["driver"]), "revision")
    require(list(report["cases"]) == list(CASES), "incomplete catalog")
    first = report["cases"]["fasta"]["builds"]
    root = Path(first["wpo"]["argv"][0]).parents[1]
    cc = first["c"]["argv"][0]
    require(root.is_absolute() and Path(cc).is_absolute(), "tool paths")
    require(report["input"] == digest(out / "input.fa") ==
            (PINS / "input.400000.fa.sha256").read_text().strip(), "stdin")
    rows, ratios = [], []
    for name, size in CASES.items():
        case = report["cases"][name]
        require(case["sources"] == sources(name) and case["expected"] == expected(name), name)
        require(set(case["builds"]) == set(ARMS), name)
        for arm, flags in ARMS.items():
            build_info = case["builds"][arm]
            require(build_info["argv"] == command(root, cc, name, arm), f"{name}/{arm} command")
            require(build_info["flags"] == flags and build_info["binary"] == digest(out / name / arm), arm)
            if arm != "c":
                code = out / name / f"{arm}-native/native.c"
                require(build_info["generated"] == digest(code) and build_info["sites"] == sites(code), name)
        blocks = case["blocks"]
        require(len(blocks) == 9, name)
        for i, order in enumerate([list(ARMS), *orders()], -1):
            b = blocks[i + 1]
            require(type(b["index"]) is int and b["index"] == i
                    and b["order"] == order and list(b["runs"]) == order, name)
            for k in ("before", "after"):
                require(len(b[k]) == 3 and all(type(x) in (int, float) and math.isfinite(x)
                                               and x >= 0 for x in b[k]), name)
            for arm, run in b["runs"].items():
                require(type(run["status"]) is int and run["status"] == 0 and run["stdout"] == case["expected"]
                        and type(run["ns"]) is int and run["ns"] > 0, arm)
        m = summarize(blocks[1:])
        ratios.append(m["experimental"] / m["wpo"])
        for b in blocks[1:]:
            for pos, arm in enumerate(b["order"]):
                rows.append([report["revision"], name, size or "FASTA 400000", b["index"], pos,
                             arm, b["runs"][arm]["ns"] / 1e6, m[arm], b["before"][0], b["after"][0],
                             case["expected"], case["builds"][arm]["binary"]])
    print("Experimental/WPO geometric mean:", geometric_mean(ratios))
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", type=Path)
    mode.add_argument("--verify", type=Path)
    parser.add_argument("--csv", type=Path)
    args = parser.parse_args()
    folder = (args.out or args.verify).resolve()
    if args.out:
        measure(folder)
    data = verify(folder)
    if args.csv:
        with args.csv.open("x", newline="") as f:
            writer = csv.writer(f, lineterminator="\n")
            writer.writerow("revision workload input block position arm elapsed_ms median_ms "
                            "load_before_1m load_after_1m stdout_sha256 binary_sha256".split())
            writer.writerows(data)
