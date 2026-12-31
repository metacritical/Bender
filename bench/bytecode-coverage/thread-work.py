"""Compare full-size catalog thread workloads, including one-worker startup.

AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "bench/micro/panel"))
import ruby_native


def compare(out, direct):
    out.mkdir(parents=True, exist_ok=False)
    vm = ROOT / "build/bender"
    sbcl = ["sbcl", "--noinform", "--no-sysinit", "--no-userinit", "--non-interactive"]
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", XDG_CACHE_HOME=str(out / "cache"))

    def invoke(label, args):
        result = subprocess.run(args, cwd=out, stdin=subprocess.DEVNULL, capture_output=True,
                                timeout=240, env=env)
        (out / f"{label}.stdout").write_bytes(result.stdout)
        (out / f"{label}.stderr").write_bytes(result.stderr)
        result.check_returncode()
        return result.stdout

    # Compile in the evidence directory so the source checkout stays clean.
    (out / "peer.lisp").write_bytes((HERE / "thread-work.lisp").read_bytes())
    invoke("compile-sbcl", [*sbcl, "--eval", '(compile-file "peer.lisp" :output-file "peer.fasl")'])
    sbcl += ["--load", out / "peer.fasl"]
    invoke("sbcl-machine", [*sbcl, "--eval", "(mapc #'disassemble '(thread-work::hello "
           "thread-work::run-workers thread-work::odd-prime-p thread-work::count-shard "
           "thread-work::fib thread-work::fib-shard))"])
    results = []
    for program in ("hello", "work"):
        src = ROOT / "bench/micro/ruby-native" / (program + ".ben")
        arms = {"vm": [vm, "--no-jit", src]}
        for backend in (["c", "direct"] if direct else ["c"]):
            exe = out / f"{program}-{backend}"
            invoke(f"build-{program}-{backend}", [vm, "build", src, "--production", "--backend",
                   backend, "--no-jit", "--no-pgo", "-o", exe])
            arms[backend] = [exe]
            invoke(f"machine-{program}-{backend}", ["objdump", "-d", exe])
        for case, (args, expected) in ruby_native.CASES.items():
            if (case == "hello") != (program == "hello"):
                continue
            expr = "(thread-work::hello)" if not args else f'(thread-work::run-workers "{args[0]}" {int(args[1])})'
            for arm, command in {**{k: [*v, *args] for k, v in arms.items()},
                                 "sbcl": [*sbcl, "--eval", expr]}.items():
                value = invoke(f"{case}-{arm}", command)
                if value != expected.encode():
                    raise ValueError(f"{case}/{arm}: {value!r}, expected {expected!r}")
            results.append({"workload": case, "expected": expected, "matched": [*arms, "sbcl"]})
            (out / "results.json").write_text(json.dumps(results, indent=2) + "\n")
            print(f"{case}: {expected.strip()}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--direct", action="store_true", help="also compare ARM64 object builds")
    args = parser.parse_args()
    compare(args.out.resolve(), args.direct)
