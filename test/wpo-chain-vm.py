"""AI-authored linked differential and optional paired VM chain control."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()


def run(work, bench):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(LC_ALL="C", XDG_CACHE_HOME=str(work / "cache"), BENDER_JIT="off",
               BENDER_NATIVE_EXECUTORS="1", BENDER_NO_PROFILE="1", BENDER_QUANTUM_REFILL="0",
               BENDER_SCHED_FAIRTICK="0", BENDER_TIMESLICE="0")
    commands = []

    def execute(*args):
        commands.append(list(map(str, args)))
        return subprocess.check_output(args, cwd=ROOT, env=env, text=True, timeout=120)

    def digest(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()

    cli = BUILD / "bender"
    archive = BUILD / "libbender.a"
    runtime = [cli, archive, BUILD / "bender.h"]
    def identity():
        revision = execute("git", "rev-parse", "HEAD").strip()
        version = execute(cli, "-v").strip()
        if bench and (BUILD != (ROOT / "build").resolve() or execute("git", "status", "--porcelain")
                      or not version.endswith("-" + execute("git", "log", "-1", "--format=%h").strip())):
            raise RuntimeError("benchmark requires a clean checkout and matching in-tree runtime")
        return revision, version, [digest(p) for p in runtime]

    before = identity()
    source = work / "chain.c"
    compiler = shlex.split(os.environ.get("CC", "cc"))
    def compile_case(directory, expr):
        directory.mkdir(exist_ok=True)
        return shlex.split(execute(cli, "--no-jit", "test/wpo-chain-vm.ben", directory / "chain.c", expr))

    def link(binary, harness, flags):
        # state.h includes unused static V2 counter helpers in this client.
        execute(*compiler, "-std=c99", "-O2", "-UNDEBUG", "-Wall", "-Wextra", "-Wno-unused-function", *flags,
                "-I", binary.parent, "-I", BUILD, "-I", "src/include", "-I", "src/conf", "-iquote",
                "src/core", harness, archive, "-lm", "-ldl", "-lpthread", "-o", binary)

    for ident, (expr, expected) in enumerate([("(+ u v)", 15), ("(- u v)", 9), ("(/ u v)", 4),
                                               ("(+ u 2)", 14), ("(- v 2)", 1), ("(* v 2)", 6),
                                               ("(/ u 2)", 6)]):
        case = work / str(ident)
        flags = compile_case(case, expr)
        link(case / "check", "test/wpo-chain-vm.c", [*flags, f"-DCHAIN_EXPECTED={expected}"])
        execute(case / "check")
    flags = compile_case(work, "(* u v)")
    for name, filename in (("check", "check.log"), ("probe", "probe.csv"), ("bench", "samples.csv")):
        if name != "check" and not bench:
            break
        binary = work / name
        harness = "test/wpo-chain-vm.c" if name == "check" else "bench/wpo_chain_vm.c"
        link(binary, harness, [*flags, "-DCHAIN_PROBE"] if name == "probe" else flags)
        output = execute(binary)
        (work / filename).write_text(output)
        print(output, end="")
    files = [*runtime, source, work / "check"]
    if bench:
        files.extend(work / p for p in ("probe", "bench", "probe.csv", "samples.csv"))
        probe, timed = [list(csv.reader(p.read_text().splitlines())) for p in files[-2:]]
        if (len(timed) != 25 or [r[:5] for r in probe] != [r[:5] for r in timed]
                or probe[0][5:] != ["attempts", "hits"] or timed[0][5:] != ["ms"]
                or any(len(r) != 6 or not math.isfinite(float(r[5])) or float(r[5]) <= 0 for r in timed[1:])):
            raise RuntimeError("probe and timed chain work disagree or timing is invalid")
    if before != identity():
        raise RuntimeError("checkout or runtime changed during linked checks")
    receipt = {"revision": before[0], "version": before[1], "commands": commands,
               "sha256": {p.name: digest(p) for p in files}}
    (work / "build.json").write_text(json.dumps(receipt, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bench", action="store_true")
    parser.add_argument("--out", type=Path, help="new directory for linked sources, binaries and results")
    args = parser.parse_args()
    if args.out:
        args.out.mkdir(parents=True)
        run(args.out.resolve(), args.bench)
    else:
        with tempfile.TemporaryDirectory(prefix="bender-chain-") as directory:
            run(Path(directory), args.bench)
