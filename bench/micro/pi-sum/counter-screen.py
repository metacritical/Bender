"""AI-authored same-image screen of scalar executor telemetry storage."""
import argparse
import itertools
import json
import os
from pathlib import Path
import runpy
import statistics
import subprocess
import time

m = runpy.run_path(str(Path(__file__).with_name("run.py")))
FIELDS = "entries edges fallbacks ops vmexits conts".split()


def run(old, out):
    out.mkdir(parents=True, exist_ok=False)
    source = Path(str(old) + "-native/native.c").read_text()
    names = ["nx_1_" + x for x in FIELDS]
    decl = "static BENDER_THREAD_LOCAL uint64_t " + ", ".join(names) + ";"
    assert source.count(decl) == 1
    grouped = source.replace(decl, "static BENDER_THREAD_LOCAL struct { uint64_t " +
                             ", ".join(FIELDS) + "; } nx_1_counts;\n" +
                             "\n".join(f"#define {n} nx_1_counts.{f}" for n, f in zip(names, FIELDS)))
    modes = {"previous": source, "grouped": grouped}
    receipt = {"authorship": "AI-authored scratch counter layout experiment", "builds": {},
               "checks": {}, "blocks": [], "image_sha256": m["digest"](str(old) + ".c"),
               "runtime_sha256": m["digest"](m["REPO"] / "build/libbender.a")}
    for arm, text in modes.items():
        unit = out / (arm + ".c")
        unit.write_text(text)
        cmd = ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
               "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", str(old) + ".c", str(unit),
               "build/libbender.a", "-lm", "-lpthread", "-o", str(out / arm)]
        subprocess.run(cmd, cwd=m["REPO"], check=True)
        receipt["builds"][arm] = dict(command=cmd[:], binary_sha256=m["digest"](out / arm))
        # Read counters in separate builds so the readout cannot affect timed code layout.
        probe = out / (arm + "-check.c")
        probe.write_text(text + '\n__attribute__((destructor)) static void report_counts(void) {\n'
                         + "".join(f'fprintf(stderr,"count {f} %llu\\n",(unsigned long long){n});\n'
                                   for f, n in zip(FIELDS, names)) + '}\n')
        cmd[cmd.index(str(unit))] = str(probe)
        cmd[-1] += "-check"
        subprocess.run(cmd, cwd=m["REPO"], check=True)
        p = subprocess.run([cmd[-1]], env=m["env"](), capture_output=True, text=True, check=True)
        receipt["checks"][arm] = {f: int(v) for _, f, v in
                                  (l.split() for l in p.stderr.splitlines() if l.startswith("count "))}
    c = receipt["checks"]
    assert set(c["previous"]) == set(FIELDS) and c["previous"] == c["grouped"] and c["previous"]["edges"] >= 40000000
    env = m["env"]()
    for order in list(itertools.permutations(modes)) * 8:
        block = {}
        for arm in order:
            load = os.getloadavg()[0]
            t = time.perf_counter()
            p = subprocess.run([out / arm], env=env, text=True, capture_output=True, check=True)
            wall = time.perf_counter() - t
            rows = [l.split() for l in p.stdout.splitlines() if l.startswith("pi ")]
            assert len(rows) == 7 and all(v == m["EXPECTED"] and 0 < float(ms) < 60000 for _, v, ms in rows)
            block[arm] = dict(ms=[float(ms) for _, _, ms in rows], wall_s=wall, load=load)
        receipt["blocks"].append(block)
    (out / "results.json").write_text(json.dumps(receipt, indent=2) + "\n")
    for arm in modes:
        print(arm, statistics.median(statistics.median(b[arm]["ms"]) for b in receipt["blocks"]))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("previous", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    run(args.previous.resolve(), args.output.resolve())
