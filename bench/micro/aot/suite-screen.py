"""AI-authored full-suite comparison. Supply the prebuilt AOT images."""
import argparse
import itertools
import json
import os
from pathlib import Path
import platform
import runpy
import shutil
from statistics import geometric_mean, median
import subprocess


HERE = Path(__file__).resolve().parent
suite = runpy.run_path(str(HERE.parent / "vm-pgo/run.py"))
check_suite = runpy.run_path(str(HERE.parent / "pi-sum/integrated-driver-panel.py"))["check_suite"]


def run(baseline, candidate, out, combined=None, admission=False, original=None):
    out.mkdir(parents=True, exist_ok=False)
    julia = shutil.which("julia")
    if not julia:
        raise ValueError("Julia missing")
    if baseline.samefile(candidate) or suite["digest"](baseline) == suite["digest"](candidate):
        raise ValueError("expected distinct baseline and candidate")
    settings = dict(BENDER_ROOT_TURN_REUSE="1", BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1",
                    BENDER_NATIVE_EXECUTORS="1", JULIA_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1",
                    VECLIB_MAXIMUM_THREADS="1", OMP_NUM_THREADS="1")
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("BENDER_", "JANET_", "JULIA_", "PI_", "LLVM_PROFILE_"))}
    env.update(settings)
    arms = {"baseline": [str(baseline)], "candidate": [str(candidate)],
            "julia": [julia, "--startup-file=no", "-t1", str(suite["JULIA"])]}
    binaries = [baseline,candidate]
    if combined:
        arms["combined"] = [str(combined)]
        binaries.append(combined)
    if original:
        if not combined or not admission:
            raise ValueError("original build control requires admission comparison")
        arms["original"]=[str(original)]
        binaries.append(original)
    arm_env = {a:dict(env) for a in arms}
    if admission:
        if not combined or not combined.samefile(candidate):
            raise ValueError("admission comparison requires the same binary in both candidate arms")
        arm_env["candidate"]["BENDER_MICRO_VM_FILL"]="0"
        arm_env["combined"]["BENDER_MICRO_VM_FILL"]="1"
    ref_file = HERE / "results-2026-12-01.json"
    ref = json.loads(ref_file.read_text())["validation"]["vm"]
    print_bytes = b"".join(f"{i} {i+1}\n".encode("ascii") for i in range(1, 100001))
    p = dict(authorship="AI-authored workload screen", host=platform.platform(), commands=arms,
             revision=suite["output"]("git","rev-parse","HEAD"), settings=settings,
             julia=subprocess.check_output([*arms["julia"][:-1], "-e",
                   "using LinearAlgebra; @show VERSION Threads.nthreads() BLAS.get_num_threads() BLAS.get_config()"],
                   text=True, env=env).strip(),
             hashes={str(f): suite["digest"](f) for f in (*binaries,suite["JULIA"],ref_file)},
             overrides={a:{k:v for k,v in e.items() if env.get(k)!=v} for a,e in arm_env.items()},
             validation={}, blocks=[])
    for a in arms.keys() - {"julia"}:
        p["validation"][a] = check_suite(arms[a], out/f"{a}.txt", arm_env[a], ref, print_bytes)
    # Balance launch position; one process at a time. Vendored harnesses
    # report best-of-five after one warm-up; preserve their own GC policies.
    if original:
        labels=list(arms)
        cycle=[tuple(labels[(i+j)%5] for j in (0,1,4,2,3)) for i in range(5)]
        orders=cycle+[order[::-1] for order in cycle]
    elif combined:
        labels = list(arms)
        cycle = [tuple(labels[(i+j)%4] for j in (0,1,3,2)) for i in range(4)]
        orders = cycle + cycle[::-1]
    else:
        orders = itertools.permutations(arms)
    for order in orders:
        p["blocks"].append({a: suite["run_suite"](arms[a], "julia" if a=="julia" else "bender", arm_env[a])
                            for a in order})
        (out/"partial.json").write_text(json.dumps(p,indent=2)+"\n")
    p["summary"] = {}
    for name in [*suite["NAMES"], "process_s"]:
        times = {a:[b[a]["wall_s"] if name=="process_s" else b[a]["kernel_ms"][name]
                    for b in p["blocks"]] for a in arms}
        med = {a:median(t) for a,t in times.items()}
        ratios = [c/b for c,b in zip(times["candidate"],times["baseline"])]
        row = dict(median=med, candidate_over_julia=med["candidate"]/med["julia"],
                   candidate_over_baseline_paired=geometric_mean(ratios),
                   candidate_faster_blocks=sum(r<1 for r in ratios))
        if combined:
            extra = [x/y for x,y in zip(times["combined"],times["candidate"])]
            row.update(combined_over_julia=med["combined"]/med["julia"],
                       combined_over_candidate_paired=geometric_mean(extra), combined_faster_blocks=sum(r<1 for r in extra))
        p["summary"][name] = row
        print(name, *(f"{med[a]:.5f}" for a in ("julia","baseline","candidate","combined") if a in med), flush=True)
    for f,h in p["hashes"].items():
        if suite["digest"](Path(f)) != h:
            raise RuntimeError(f"{f} changed during panel")
    (out/"results.json").write_text(json.dumps(p,indent=2,allow_nan=False)+"\n")
    (out/"partial.json").unlink()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for k in ("baseline","candidate","output"):
        parser.add_argument(k,type=Path)
    parser.add_argument("--combined",type=Path)
    parser.add_argument("--admission",action="store_true")
    parser.add_argument("--original",type=Path)
    args = parser.parse_args()
    run(args.baseline.resolve(), args.candidate.resolve(), args.output.resolve(), args.combined and args.combined.resolve(),
        args.admission, args.original and args.original.resolve())
