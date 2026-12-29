"""AI-authored check-size boundary coverage. These counts are not timings."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from functools import partial
import json
import os
from pathlib import Path
import subprocess
import tempfile
from typing import Callable

from bench_all import PASSES, ROOT
from full_catalog import EXT, GAME, MANIFEST


EXTENDED_CASES = ("lru", "coro-prime-sieve", "json-serde", "nbody", "spectral-norm")


@dataclass(frozen=True)
class Case:
    name: str
    source: Path
    args: tuple[str, ...]
    verify_stdout: Callable[[bytes], bool]
    stdin: bytes | None = None
    cwd: Path | None = None


def game_case(name):
    game = Path(GAME.HERE)
    size, _, expected = GAME.t.CASES[name]
    oracle = (game / "expected" / expected).read_bytes()
    stdin = None if size is not None else (game / "expected/input.1000.fa").read_bytes()
    args = () if size is None else (str(size),)
    return Case(name, game / (name + ".ben"), args, lambda stdout: stdout == oracle, stdin=stdin)


def verify_extended(entry, stdout):
    return EXT.verify(MANIFEST, entry, "check", stdout.decode("utf-8"))


def extended_cases():
    extended = Path(EXT.EXT)
    entries = {entry["benchmark"]: entry for entry in MANIFEST["entries"] if entry["lang"] == "bender"}
    for name in EXTENDED_CASES:
        entry = entries[name]
        rule = MANIFEST["benchmarks"][name]
        source_file, = entry["files"]
        source = extended / entry["src_dir"] / source_file
        cwd = extended / name / rule["cwd"] if "cwd" in rule else None
        yield Case(f"extended-{name}", source, tuple(rule["check"]),
                   partial(verify_extended, entry), cwd=cwd)


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def run_case(root, case, wpo, machine=False, regions=False, strips=False, helpers=False):
    base = root / (case.name + ("-on" if wpo else "-off"))
    base.mkdir()
    exe = base / "app"
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1")
    env.update({"BENDER_WPO_" + key: str(int(wpo)) for key in PASSES})
    if machine or regions or strips or helpers:
        # This runner invokes --aot directly. Mirror the WPO build profile's
        # master switch and use the same scheduling policy in both arms.
        env.update(BENDER_WPO_PGO=str(int(wpo)), BENDER_WPO_AOT_MACHINE=str(int(wpo and machine)),
                   BENDER_WPO_AOT_REGIONS=str(int(wpo and regions)),
                   BENDER_WPO_AOT_STRIPS=str(int(wpo and strips)),
                   BENDER_WPO_AOT_HELPERS=str(int(wpo and helpers)))
        if machine:
            env["BENDER_TIMESLICE"] = "0"
    with (base / "build.log").open("wb") as log:
        subprocess.run([ROOT / "build/bender", "--aot", case.source,
                        "--native", "--no-jit", "--native-telemetry", "--no-auto-pgo",
                        "-o", exe], env={**env, "BENDER_WPO_SITES": "1"}, stdout=log, stderr=subprocess.STDOUT,
                       cwd=ROOT, check=True, timeout=300)

    def execute(label, **flags):
        path = base / (label + ".json")
        args = [exe, "--work-profile", path, *case.args]
        result = subprocess.run(args, input=case.stdin, cwd=case.cwd or base, capture_output=True,
                                env={**env, **flags}, timeout=120, check=True)
        require(case.verify_stdout(result.stdout), f"{base.name}/{label}: incorrect output")
        work = json.loads(path.read_text())
        extra = Path(str(path) + ".sites.json")
        if not flags:
            require(not extra.exists(), "sidecar enabled without opt-in")
            return result.stdout, work
        data = json.loads(extra.read_text())
        require(data["schema"] == 1 and data["dropped"] == data["truncated"] == 0,
                f"{base.name}/{label}: incomplete data")
        sites = data["sites"]
        require(bool(sites), f"{base.name}/{label}: no original-PC counts")
        for row in sites:
            require(0 <= row["pc"] < row["words"] and row["op"].startswith("JOP_"), row)
        totals = {k: sum(row[k] for row in sites)
                  for k in ("entries", "dispatches", "exits", "interrupts", "labels",
                            "boundaries", "number_misses", "int32_misses", "backedge_polls",
                            "byte_reads", "trained_read_hits", "trained_read_misses", "inline_hits",
                            "machine_hits", "machine_misses", "machine_recoveries", "span_hits", "span_misses",
                            "strip_ops", "helper_ops", "helper_returns", "forward_hits", "forward_misses")}
        if not (wpo and strips):
            require(totals["strip_ops"] == 0, f"{base.name}: strip operations without opt-in")
        if not (wpo and helpers):
            require(totals["helper_ops"] == totals["helper_returns"] == 0,
                    f"{base.name}: helper operations without opt-in")
        if case.name == "fasta":
            require(totals["labels"] > 0 and totals["boundaries"] > 0
                    and totals["backedge_polls"] > 0, "missing generated events")
        for key, field in (("dispatches", "interpreted_dispatches"), ("exits", "vm_exits")):
            require(totals[key] == work["deterministic"][field], (base.name, totals, work))
        for key, prior, field in (("count", "prior_allocations", "allocations"),
                                  ("bytes", "prior_bytes", "requested_bytes")):
            total = data[prior] + sum(row[key] for row in data["allocations"])
            require(total == work["advisory_gc"][field], (base.name, total, work["advisory_gc"]))
        event = "exits" if totals["exits"] else "dispatches"
        top = sorted(sites, key=lambda r: -r[event])[:3]
        print(base.name, label, totals, f"top_{event}",
              [(r["name"], r["pc"], r["op"], r[event]) for r in top if r[event]],
              "continuation_refusals", work["deterministic"]["continuation_refusals"],
              flush=True)
        return result.stdout, work

    stdout, reference = execute("plain")
    observed_stdout, observed = execute("sites", BENDER_WPO_SITES="1")
    require(stdout == observed_stdout, f"{base.name}: profiling changed stdout")
    require(reference["deterministic"] == observed["deterministic"], f"{base.name}: changed work")
    if case.name == "fasta":
        require(observed["deterministic"]["vm_exits"] > 0, "no native boundaries")
        forced_stdout, forced = execute("forced", BENDER_WPO_SITES="1", BENDER_NATIVE_FORCE_DEOPT="1",
                                        BENDER_NATIVE_NO_CONTINUATION="1")
        require(stdout == forced_stdout, "FASTA forced fallback changed stdout")
        require(forced["deterministic"]["chained_calls"] == 0, "unexpected native transfer")
    return stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="new directory for build logs and work profiles")
    parser.add_argument("--all", action="store_true", help="all nine Game cases")
    parser.add_argument("--machine", action="store_true",
                        help="enable the machine frame path with WPO; disable time slicing in both arms")
    parser.add_argument("--regions", action="store_true",
                        help="enable interior arithmetic regions with WPO")
    parser.add_argument("--strips", action="store_true",
                        help="lower arithmetic through machine SSA within unboxed loop strips")
    parser.add_argument("--helpers", action="store_true",
                        help="lower arithmetic through machine SSA in guarded helper bodies")
    parser.add_argument("--extended", action="store_true",
                        help="also check canonical extended LRU, coroutine sieve, JSON, nbody and spectral norm")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        root = (args.out or Path(scratch)).resolve()
        if args.out:
            root.mkdir(parents=True)
        cases = [game_case(name) for name in (GAME.t.CASES if args.all else ("fasta", "nbody"))]
        if args.extended:
            cases.extend(extended_cases())
        for case in cases:
            off = run_case(root, case, False, args.machine, args.regions, args.strips, args.helpers)
            on = run_case(root, case, True, args.machine, args.regions, args.strips, args.helpers)
            require(off == on, f"{case.name}: WPO off/on stdout differs")


if __name__ == "__main__":
    main()
