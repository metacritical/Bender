"""AI-authored experiment: reuse six ordered product workspaces; leave RNG/packing unchanged."""
import argparse
import json
import os
from pathlib import Path
from statistics import median

import normal
from normal_check import exact
import small
from small_check import ROW_OFFSETS, SUITE, compare, helpers
from small_diag import aot, line, sha, spawn


def transform(src):
    src = small.replace_once(src, r"^\(defn trace4 \[g n\]$", "(defn trace4 [g work2 work4 n]")
    src = small.replace_once(src, r"^  \(def g2 \(matmul! \(tvec/new :f64 \(\* n n\)\) g g n\)\)$",
                             "  (def g2 (matmul! work2 g g n))")
    src = small.replace_once(src, r"^  \(def g4 \(matmul! \(tvec/new :f64 \(\* n n\)\) g2 g2 n\)\)$",
                             "  (def g4 (matmul! work4 g2 g2 n))")
    workspaces = "\n".join(f"  (def {p}{suffix} (tvec/new :f64 {n}))"
                         for p,n in (("P",400),("Q",100)) for suffix in ("g","2","4"))
    src = small.replace_once(src, r"^  \(for it 0 t$", workspaces + "\n  (for it 0 t")
    for name, case, length, inner, width in (("P","v",400,5,20),("Q","w",100,10,10)):
        start = f"(put {case} it (trace4 (gram! (tvec/new :f64 {length}) {name} {inner} {width}) {width}))"
        end = f"(put {case} it (trace4 (gram! {name}g {name} {inner} {width}) {name}2 {name}4 {width}))"
        if src.count(start) != 1:
            raise ValueError(f"expected exactly one {name} product site")
        src = src.replace(start,end)
    return src


DRIVER = """
(defn lane [] (get-in (proc/lanes-stats) [:lanes 0]))
(defn run-real []
  (assert (= (randmatstat 1000) 0.8104067694291972)))
(run-real)
(gccollect)
(def before (lane))
(def start (os/clock :monotonic))
(run-real)
(def elapsed (- (os/clock :monotonic) start))
(def after (lane))
(printf "sample,%.9f,%d,%d" elapsed (- (after :tasks-run) (before :tasks-run))
        (- (after :global-minors) (before :global-minors)))
"""


def run(out, bender, pairs):
    out.mkdir(mode=0o700,parents=True,exist_ok=False)
    cc = "cc"
    small_path, normal_path = out/"small.so",out/"normal.so"
    small.build_module(small_path,cc)
    normal.build_module(normal_path,cc)
    env = {k:v for k,v in os.environ.items() if not k.startswith(("BENDER_","JANET_"))}
    env.update(BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NATIVE_TVEC="1",
               BENDER_SMALL_MATRIX_MODULE=str(small_path), BENDER_NORMAL_PREP_MODULE=str(normal_path))
    row = spawn(["patch","-s","-f","-F","0","-o","-",SUITE,ROW_OFFSETS])
    base = normal.transform(small.transform(row))
    arms = {"allocate":base,"reuse":transform(base)}
    commands = {}
    receipts = {}
    for arm, src in arms.items():
        source = out/(arm+"-exact.ben")
        source.write_text(exact(src))
        binary, ids = aot(source,out/(arm+"-proof"),bender,cc,env,["trace4","randmatstat"])
        trace = out/(arm+"-exact.bin")
        spawn(binary, env={**env,"BENDER_SMALL_MATRIX_TRACE":str(trace),"BENDER_SMALL_MATRIX_CANDIDATE":"1"})
        if arm=="reuse":
            compare(out/"allocate-exact.bin",trace)
        timer = out/(arm+"-timed.ben")
        timer.write_text(helpers(src)+DRIVER)
        cmd, _ = aot(timer,out/(arm+"-timed"),bender,cc,env,["trace4","randmatstat"])
        commands[arm] = cmd
        receipts[arm] = dict(trace_sha256=sha(trace), executor_ids=ids, timing_binary_sha256=sha(cmd[0]))
    blocks = []
    for i in range(pairs):
        block = {}
        for arm in (tuple(arms) if i%2==0 else tuple(arms)[::-1]):
            elapsed,tasks,minors = line(spawn(commands[arm],env=env),"sample").split(",")
            block[arm] = dict(warm_ms=float(elapsed)*1000,tasks=int(tasks),minor_collections=int(minors))
        blocks.append(block)
    obs = dict(authorship="AI-authored unscored product workspace experiment", receipts=receipts, blocks=blocks)
    if blocks:
        obs["median_ms"] = {a:median(b[a]["warm_ms"] for b in blocks) for a in arms}
    (out/"product-workspaces.json").write_text(json.dumps(obs,indent=2)+"\n")
    print(obs.get("median_ms","ordered workspace differential passed"))


if __name__=="__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path)
    p.add_argument("--bender",type=Path,default=normal.REPO/"build/bender")
    p.add_argument("--pairs",type=int,default=0,help="positive even for exploratory measurements")
    a = p.parse_args()
    if a.pairs<0 or a.pairs%2:
        p.error("pairs must be even and nonnegative")
    run(a.output.resolve(),a.bender.resolve(),a.pairs)
