"""AI-authored linked differential and optional paired VM chain control."""
import argparse
import hashlib
import json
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
    source = work / "chain.c"
    flags = shlex.split(execute(cli, "--no-jit", "test/wpo-chain-vm.ben", source))
    compiler = shlex.split(os.environ.get("CC", "cc"))
    for name, harness in (("check", "test/wpo-chain-vm.c"), ("bench", "bench/wpo_chain_vm.c")):
        if name == "bench" and not bench:
            break
        binary = work / name
        # state.h includes unused static V2 counter helpers in this client.
        execute(*compiler, "-std=c99", "-O2", "-UNDEBUG", "-Wall", "-Wextra", "-Wno-unused-function", *flags,
                "-I", work, "-I", BUILD, "-I", "src/include", "-I", "src/conf", "-iquote",
                "src/core", harness, archive, "-lm", "-ldl", "-lpthread", "-o", binary)
        output = execute(binary)
        (work / ("samples.csv" if name == "bench" else "check.log")).write_text(output)
        print(output, end="")
    files = [cli, archive, BUILD / "bender.h", source, work / "check"]
    if bench:
        files.extend([work / "bench", work / "samples.csv"])
    receipt = {"revision": execute("git", "rev-parse", "HEAD").strip(),
               "version": execute(cli, "-v").strip(), "commands": commands,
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
