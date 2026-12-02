"""AI-authored, unscored cross-language check on identical normal variates."""
import argparse
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
s = runpy.run_path(str(HERE.parent / "vm-pgo/run.py"))


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"unexpected fixture anchor: {old}")
    return text.replace(old, new)


def run(before, after, out):
    out.mkdir(parents=True, exist_ok=False)
    env = {k:v for k,v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "JULIA_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1", JULIA_NUM_THREADS="1",
               OPENBLAS_NUM_THREADS="1", OMP_NUM_THREADS="1", VECLIB_MAXIMUM_THREADS="1")
    files, hashes = [], {}
    for name,path in (("baseline",before),("candidate",after)):
        src = path.read_text().split("# --------------------------------------------------- matrix multiply BLAS")[0]
        # Dump matrices after generation but before assembly of either block matrix.
        # Store values as binary64, not decimal text.
        src = once(src, "(defn randmatstat [t]", """
(def output (file/open (os/getenv "MATRIX_CHECK") :wb))
(def buf (buffer/new 8192))
(defn dump [a]
  (buffer/clear buf)
  (each x a (buffer/push-float64 buf :le x))
  (file/write output buf))
(defn randmatstat [t]""")
        src = once(src,"(def P (array/new-filled", "(dump a) (dump b) (dump c) (dump d)\n    (def P (array/new-filled")
        src = once(src,"(/ (sample-std v) (mean v)))","""(dump v) (dump w)
   (dump @[(/ (sample-std v) (mean v)) (/ (sample-std w) (mean w))]))
(randmatstat 1000)
(file/close output)
(os/exit 0)""")
        prog = out/f"{name}.ben"
        data = out/f"{name}.bin"
        prog.write_text(src)
        subprocess.run([s["REPO"]/"build/bender", prog], env=dict(env, MATRIX_CHECK=str(data)), check=True)
        if data.stat().st_size != 8*(100000+2000+2):
            raise ValueError(f"incorrect record count: {data}")
        files.append(data)
        hashes[name] = {"source":s["digest"](path), "probe":s["digest"](prog), "data":s["digest"](data)}
    if files[0].read_bytes() != files[1].read_bytes():
        raise ValueError("RNG stream, trace vector or statistic changed")
    cmd = [shutil.which("julia"), "--startup-file=no", "-t1", HERE/"shared-matrix-statistics.jl", files[0]]
    answer = subprocess.check_output(cmd, text=True, env=env).strip()
    receipt = dict(authorship="AI-authored unscored same-input check", hashes=hashes, bytes=files[0].stat().st_size,
                   julia=answer, julia_probe_sha256=s["digest"](HERE/"shared-matrix-statistics.jl"))
    (out/"checks.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print(answer)


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("baseline_source","candidate_source","output"):
        p.add_argument(key,type=Path)
    args=p.parse_args()
    run(args.baseline_source.resolve(),args.candidate_source.resolve(),args.output.resolve())
