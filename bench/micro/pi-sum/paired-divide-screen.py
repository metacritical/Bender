"""AI-authored ARM64 feasibility screen; transforms only a scratch pi-sum executor."""
import argparse
import itertools
import json
from pathlib import Path
import runpy
import statistics
import subprocess
import time

m = runpy.run_path(str(Path(__file__).with_name("run.py")))


def run(old, root):
    root.mkdir(parents=True, exist_ok=False)
    source = Path(str(old) + "-native/native.c").read_text()
    loop = "for (; nxss_done_ < nxss_count_; ++nxss_done_) {"
    if source.count(loop) != 1 or "nxss_s3_ = nxss_s3_ + nxss_s9_;" not in source:
        raise ValueError("unexpected pi executor")
    vector = """
#if !defined(BENDER_NATIVE_RETIRE_CENSUS) || !BENDER_NATIVE_RETIRE_CENSUS
typedef double pair64 __attribute__((vector_size(16)));
for (; nxss_done_ + 2 <= nxss_count_; nxss_done_ += 2) {
    int64_t i = nxss_i4_;
    nxss_i7_ = (i+1)*(i+1);
    nxss_i8_ = 1;
    pair64 divisors = {(double)(i*i), (double)nxss_i7_};
    __asm__ volatile("" : "+w"(divisors));
    pair64 terms = (pair64){1.0, 1.0} / divisors;
    nxss_s3_ += terms[0];
    nxss_s9_ = terms[1];
    nxss_s3_ += nxss_s9_;
    nxss_i4_ += 2;
#if BENDER_NATIVE_TELEMETRY
    nxl_edges_ += 2; nxl_ops_ += 16;
#endif
}
#endif
"""
    modes = dict(previous=source, unroll=source.replace(loop, "#pragma clang loop unroll_count(4)\n" + loop),
                 paired=source.replace(loop, vector + loop))
    hashes = {}
    for arm, text in modes.items():
        unit = root / (arm + ".c")
        unit.write_text(text)
        cmd = ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
               "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", str(old) + ".c", unit,
               "build/libbender.a", "-lm", "-lpthread", "-o", root / arm]
        subprocess.run(cmd, cwd=m["REPO"], check=True)
        hashes[arm] = [m["digest"](unit), m["digest"](root / arm)]
    blocks = []
    for order in list(itertools.permutations(modes)) * 2:
        block = {}
        for arm in order:
            start = time.perf_counter()
            proc = subprocess.run([root / arm], env=m["env"](), text=True, capture_output=True, check=True)
            wall = time.perf_counter() - start
            rows = [l.split() for l in proc.stdout.splitlines() if l.startswith("pi ")]
            if len(rows) != 7 or not all(v == m["EXPECTED"] and 0 < float(t) < 60000 for _, v, t in rows):
                raise ValueError(proc.stdout)
            block[arm] = dict(ms=[float(t) for _, _, t in rows], wall_s=wall)
        blocks.append(block)
    receipt = dict(authorship="AI-authored scratch experiment", hashes=hashes,
                   runtime=m["digest"](m["REPO"] / "build/libbender.a"), image=m["digest"](str(old) + ".c"),
                   blocks=blocks)
    (root / "results.json").write_text(json.dumps(receipt, indent=2) + "\n")
    for arm in modes:
        print(arm, statistics.median(statistics.median(b[arm]["ms"]) for b in blocks))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("previous", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    run(args.previous.resolve(), args.output.resolve())
