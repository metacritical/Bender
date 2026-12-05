"""AI-authored warm main-thread stack profiles; sampling runs are never scored."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from refresh import CONTROLS, JULIA, NAMES, ROOT
from refresh_inputs import sha

BENDER_DRIVER = '''
(defn timeit [name thunk]
  (when (= name (os/getenv "HOT_ROW"))
    (def warm (thunk))
    (gccollect)
    (print "ready")
    (flush)
    (var value warm)
    (while (not (os/stat (os/getenv "HOT_STOP")))
      (repeat 4 (set value (thunk))))
    (assert (= warm value))
    (printf "done,%.17g" value)))

'''


def measure(panel, out):
    out.mkdir(parents=True, exist_ok=False)
    bench = HERE.parent / "upstream"
    suite = json.loads((panel / "receipt.json").read_text())
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JULIA_", "HOT_"))}
    env.update(CONTROLS, BENDER_TOOLS=str(ROOT / "tools"), BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_FILL_PRIMITIVES="1", BENDER_BLAS_LIB=str(panel / "openblas64.dylib"))
    source = bench / "bender/perf.ben"
    julia = bench / "julia/perf.jl"
    assert suite["source_sha256"] == {"bender": sha(source), "julia": sha(julia)}
    src = source.read_text()
    probe = out / "probe.ben"
    probe.write_text(src[:src.index("(defn timeit")] + BENDER_DRIVER + src[src.index("# ------"):])
    exe = out / "app"
    vm = ROOT / "build/bender"
    with (out / "emit.log").open("w") as log:
        subprocess.run([vm, "--aot", probe, "--native", "--no-auto-pgo", "-o", exe], check=True,
                       env=env, stdout=log, stderr=subprocess.STDOUT)
    subprocess.run([*JULIA, HERE / "hotspots.jl", out, julia], env=env, check=True, timeout=180)
    parse = runpy.run_path(str(HERE / "quicksort/measure.py"))["stack_summary"]
    manifest = (out / "app-native/native-executors.txt").read_text().splitlines()
    defs = {f"nx_{line.split()[0]}": line.split()[1] for line in manifest}
    report = {"authorship": "AI-authored exclusive warm stack samples; not suite scores",
              "panel_sha256": sha(panel / "receipt.json"), "app_sha256": sha(exe),
              "julia_version": suite["julia_version"], "rows": {}}
    for row in NAMES:
        stop = out / (row + ".stop")
        report_file = out / (row + ".stacks")
        with (out / (row + ".err")).open("w") as err, subprocess.Popen(
                [exe], stdout=subprocess.PIPE, stderr=err, text=True,
                env=env | {"HOT_ROW": row, "HOT_STOP": str(stop)}) as proc:
            try:
                assert proc.stdout.readline().strip() == "ready", row
                subprocess.run(["/usr/bin/sample", str(proc.pid), "2", "1", "-file", report_file],
                               capture_output=True, check=True, timeout=30)
                stop.touch()
                assert proc.communicate(timeout=30)[0].strip() == "done," + suite["bender_checks"][row]
                assert not proc.returncode
            finally:
                if proc.poll() is None:
                    proc.kill()
        bender = parse(report_file)
        counts = {defs.get(k, k): n for k, n in bender["exclusive_symbols"].items()}
        julia_counts = Counter()
        flat = (out / (row + ".flat")).read_text()
        for line in flat.splitlines():
            match = re.match(r"^\s*\d+\s+(\d+)\s+(.+?)\s+(\?|-?\d+)\s+(.+)$", line)
            if match and int(match[1]):
                julia_counts[match[2].strip() + ": " + match[4].split("(")[0]] += int(match[1])
        total = int(re.search(r"Total snapshots: (\d+)", flat)[1])
        # Julia's flat view may omit an unidentified leaf; keep it in the denominator.
        assert total >= sum(julia_counts.values()) > 0
        report["rows"][row] = {"bender_samples": bender["main_thread_wall_samples"],
                               "bender_exclusive": counts, "bender_stack_sha256": sha(report_file),
                               "julia_samples": total, "julia_exclusive": dict(julia_counts.most_common()),
                               "julia_flat_sha256": sha(out / (row + ".flat"))}
        (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")
        print(row, next(iter(counts)), julia_counts.most_common(1), flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("panel", type=Path)
    p.add_argument("out", type=Path)
    args = p.parse_args()
    measure(args.panel.resolve(), args.out.resolve())
