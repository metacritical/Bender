"""AI-authored clean qualification driver. Run from a disposable checkout."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="new directory outside the checkout")
    parser.add_argument("--measure", action="store_true", help="include uninstrumented timings")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--storage", action="store_true", help="run the three storage controls instead")
    mode.add_argument("--results", action="store_true", help="qualify guarded return propagation and forwarding")
    mode.add_argument("--names", action="store_true", help="isolate named Spec candidate collection")
    mode.add_argument("--name-layouts", action="store_true", help="isolate dispatch with named Specs enabled")
    mode.add_argument("--indices", action="store_true", help="qualify vector indices and isolate their N-body cost")
    mode.add_argument("--reuse", action="store_true", help="qualify guarded f64 load reuse")
    mode.add_argument("--induction", action="store_true", help="qualify guarded S32 induction ranges")
    mode.add_argument("--array-induction", action="store_true", help="qualify ordinary array induction")
    mode.add_argument("--array-reuse", action="store_true", help="qualify ordinary array read reuse")
    mode.add_argument("--array-reuse-entry", action="store_true",
                      help="qualify ordinary array read reuse with an entry alias guard")
    mode.add_argument("--array-transfer", action="store_true", help="qualify ordinary array transfer")
    mode.add_argument("--nested", action="store_true", help="qualify nested S32 induction")
    mode.add_argument("--shadow", action="store_true", help="qualify nested S32 endpoint reuse")
    mode.add_argument("--variants", action="store_true", help="compare single and multiple receiver layouts")
    mode.add_argument("--finite-index", action="store_true", help="qualify finite index proofs and VM-owned chains")
    mode.add_argument("--pair-joins", action="store_true", help="qualify standalone and AOT pair diamonds")
    parser.add_argument("--only", choices=("fannkuch", "nbody", "k-nucleotide"))
    args = parser.parse_args()
    if args.only and not args.storage:
        parser.error("--only requires --storage")
    os.chdir(ROOT)
    out = args.out.resolve()
    if out == ROOT or ROOT in out.parents:
        parser.error("choose a new directory outside the checkout so make clean preserves the evidence")
    if subprocess.check_output(["git", "status", "--porcelain"]):
        parser.error("qualification requires a clean checkout")
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    short = subprocess.check_output(["git", "log", "-1", "--format=%h"], text=True).strip()
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items()
           if k not in ("ARGS", "MAKEOVERRIDES", "GNUMAKEFLAGS", "DIRECT_JIT_LOOPS", "NATIVE_COMMIT_PROBE")
           and not k.startswith(("BENDER_", "JANET_", "WPO_", "MAKEFLAGS", "MFLAGS"))}
    env["XDG_CACHE_HOME"] = str(out / "cache")
    (out / "cache").mkdir()
    (out / "aot").mkdir()
    env["BENDER_AOT_TEST_ROOT"] = str(out / "aot")
    env["SPEC_RESULTS"] = str(out)
    commands = []

    def make(*targets):
        cmd = ["make", "NATIVE_EXECUTORS=1", *targets]
        print(" ".join(cmd), flush=True)
        commands.append(cmd)
        subprocess.run(cmd, check=True, env=env)

    make("clean")
    if (ROOT / "build").exists():
        raise RuntimeError("cleanup left a build directory")
    make("-j6", "all")
    version = subprocess.check_output(["build/bender", "-v"], env=env, text=True).strip()
    print(f"compiler {version} source {rev}", flush=True)
    if not version.endswith("-" + short):
        raise RuntimeError("stale compiler")

    def hashes():
        return {name: hashlib.sha256((ROOT / "build" / name).read_bytes()).hexdigest()
                for name in ("bender", "libbender.a", "bender.h")}

    before = hashes()
    controls = {}
    verify = "" if args.measure else " --verify-only"
    if args.pair_joins:
        make("-k", "test-wpo-machine-c", "test-wpo-global-call", "test-wpo-early-live",
             "test-wpo-early-tier", "test-wpo-loop-array", "test-install-aot", "test-bender-doc")
        make("test-wpo-aot-join")
        if args.measure:
            make("test-wpo-aot-join", 'ARGS=--out "$$SPEC_RESULTS/aot-joins"')
            source = Path("bench/wpo_join_control.c")
            shutil.copyfile(source, out / source.name)
            binary = out / "join-control"
            cmd = ["/usr/bin/cc", "-std=c99", "-O2", "-ffp-contract=off", "-fno-fast-math",
                   "-frounding-math", "-ftrapping-math", "-Wall", "-Wextra", "-Werror",
                   str(source), "-o", str(binary)]
            commands.append(cmd)
            subprocess.run(cmd, check=True, env=env)
            cmd = ["make", "-s", "NATIVE_EXECUTORS=1", "bench-wpo-join-live"]
            commands.append(cmd)
            with (out / "joins.csv").open("xb") as stream:
                subprocess.run(cmd, stdout=stream, check=True, env=env)
            commands.append([str(binary)])
            with (out / "control.csv").open("xb") as stream:
                subprocess.run(commands[-1], stdout=stream, check=True, env=env)
            subprocess.run(["python3", "-B", "bench/wpo_join_report.py", out / "joins.csv",
                            "--control", out / "control.csv"], check=True, env=env)
            controls = {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                        for p in (source, binary, out / "joins.csv", out / "control.csv")}
    elif args.finite_index:
        make("-k", "test-wpo-layout-report", "test-wpo-loop-array", "test-wpo-machine-c",
             "test-wpo-global-call", "test-install-aot", "test-bender-doc")
        make("bench-wpo-layout", 'ARGS=--finite-index --out "$$SPEC_RESULTS/layout"' + verify)
        if args.measure:
            subprocess.run(["python3", "-B", "bench/wpo_layout_report.py", out / "layout/results.json",
                            out / "layout.csv"], check=True, env=env)
            make("bench-wpo-chain-vm", 'ARGS=--out "$$SPEC_RESULTS/chain"')
            subprocess.run(["python3", "-B", "bench/wpo_chain_report.py", out / "chain",
                            out / "chain.csv"], check=True, env=env)
    elif args.variants:
        if args.measure:
            make("test-wpo-vector-variants", 'ARGS=--results "$$SPEC_RESULTS/results.json"')
        else:
            make("test-wpo-vector-variants")
    elif any((args.indices, args.reuse, args.induction, args.nested, args.shadow,
              args.array_induction, args.array_reuse, args.array_reuse_entry, args.array_transfer)):
        target, flag = (("array-transfer", "array-transfer") if args.array_transfer else
                        ("array-reuse", "array-reuse-entry") if args.array_reuse_entry else
                        ("array-reuse", "array-reuse") if args.array_reuse else
                        ("array-induction", "array-induction") if args.array_induction else
                        ("vector-index", "indices") if args.indices else
                        ("nested-induction", "shadow") if args.shadow else
                        ("nested-induction", "nested") if args.nested else
                        ("vector-reuse", "reuse") if args.reuse else ("induction", "induction"))
        make("test-wpo-" + target)
        make("bench-wpo-storage", 'ARGS=--out "$$SPEC_RESULTS/storage" --' + flag + verify)
    elif args.name_layouts:
        make("test-wpo-spec-names", 'ARGS=--layouts' + (' --measure "$$SPEC_RESULTS/layouts.json"' if args.measure else ''))
    elif args.names:
        if args.measure:
            make("bench-wpo-spec-names", 'ARGS="$$SPEC_RESULTS/names.json"')
        else:
            make("test-wpo-spec-names")
    elif args.results:
        if args.measure:
            make("bench-wpo-spec-results", 'ARGS="$$SPEC_RESULTS/results.json"')
            make("test-wpo-aot-forward", 'ARGS=--out "$$SPEC_RESULTS/forward.json"')
        else:
            make("test-wpo-spec", "test-wpo-aot-forward")
    elif args.storage:
        targets = {"fannkuch": "test-wpo-s32-flow", "nbody": "test-wpo-f64-flow",
                   "k-nucleotide": "test-wpo-table-reuse"}
        for name in ([args.only] if args.only else targets):
            make(targets[name])
        select = f" --only {args.only}" if args.only else ""
        make("bench-wpo-storage", 'ARGS=--out "$$SPEC_RESULTS/storage"' + verify + select)
    else:
        if args.measure:
            make("bench-wpo-spec", 'ARGS="$$SPEC_RESULTS/guard.json"')
            make("test-wpo-s32-flow", 'ARGS=--out "$$SPEC_RESULTS/signed.json"')
        else:
            make("test-wpo-spec")
            make("test-wpo-s32-flow")
        make("bench-wpo-spec-layout", 'ARGS=--out "$$SPEC_RESULTS/layout"' + verify)
    if (hashes() != before or subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip() != rev
            or subprocess.check_output(["git", "status", "--porcelain"])):
        raise RuntimeError("build inputs changed during qualification")
    receipt = dict(revision=rev, compiler=version, sha256=before, commands=commands)
    if controls:
        receipt["pair_join_files"] = controls
    (out / "build.json").write_text(json.dumps(receipt, indent=2) + "\n")
    if controls:
        subprocess.run(["python3", "-B", "bench/wpo_join_export.py", out, out / "combined.csv"],
                       check=True, env=env)


if __name__ == "__main__":
    main()
