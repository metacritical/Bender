"""AI-authored same-binary auto-tier screen: canonical suite plus a hot residual leaf."""
import argparse
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "bench/micro/aot-parity"))
from panel import checked_rows
from panel_build import SETTINGS, SUITE, sha


def main(out):
    out.mkdir(parents=True, exist_ok=False)
    env = {**SETTINGS, "PATH": os.environ["PATH"], "HOME": str(out), "BENDER_TOOLS": str(ROOT / "tools")}
    env.pop("BENDER_NATIVE_ARRAY_REGIONS")
    env.pop("BENDER_JIT")
    oracle = json.loads((ROOT / "bench/micro/aot-parity/array-scan/ordinary-panel.json").read_text())["checks"]
    form = "y"
    for _ in range(12):
        form = f"(+ (* {form} x) y)"
    leaf = out / "leaf.ben"
    leaf.write_text('''(defn main [&]
  (unless (os/getenv "STARTUP_ONLY")
    (def f (eval-string "(fn [x y] FORM)"))
    (for trial 0 7
      (var total 0)
      (def start (os/clock :monotonic))
      (for i 0 200000 (+= total (f 0.5 (band i 15))))
      (printf "%.9f,%.17g" (- (os/clock :monotonic) start) total))))
'''.replace("FORM", form))
    def run(cmd, **opts):
        start = time.monotonic()
        p = subprocess.run(cmd, env={**env, **opts}, check=True, capture_output=True, text=True, timeout=180)
        return p, (time.monotonic() - start) * 1000

    report = {"authorship": "AI-authored ordinary native AOT plus auto leaf tier, same binary per pair"}
    for label, src in (("leaf", leaf), ("suite", SUITE)):
        exe = out / label if label != "leaf" else out / "leaf-app"
        _, build_ms = run([ROOT / "build/bender", "--aot", src, "--native", "--no-auto-pgo", "-o", exe])
        checks = {"BENDER_JIT_REPORT": "1"}
        if label == "suite":
            checks["BENDER_MICRO_CHECK_FILE"] = str(out / "printed")
        proof, _ = run([exe], **checks)
        witness = [l for l in proof.stderr.splitlines() if l.startswith("auto-jit:")][-1]
        if label == "suite":
            assert checked_rows(label, proof.stdout, "check", True) == oracle["values"]
            assert sha(out / "printed") == oracle["print_sha256"]
        else:
            assert "compiled=0 " not in witness and " entries=0 " not in witness
        blocks = []
        for i in range(8):
            block = {}
            for arm in (("off", "auto") if i % 2 == 0 else ("auto", "off")):
                p, ms = run([exe], BENDER_JIT=arm)
                if label == "suite":
                    rows = {k: float(v) for k, v in checked_rows(label, p.stdout, "bender").items()}
                else:
                    data = [l.split(",") for l in p.stdout.splitlines()]
                    assert len(data) == 7 and all(float(v) == 1500000 * (2 - 2**-12) for _, v in data)
                    rows = {"kernel": 1000 * median(float(t) for t, _ in data[1:])}
                    rows["startup_load_exit"] = run([exe], BENDER_JIT=arm, STARTUP_ONLY="1")[1]
                block[arm] = {**rows, "process_ms": ms}
            blocks.append(block)
        summary = {}
        for k in blocks[0]["off"]:
            ratios = [b["auto"][k] / b["off"][k] for b in blocks]
            summary[k] = {a: median(b[a][k] for b in blocks) for a in ("auto", "off")}
            summary[k].update(paired_ratio=median(ratios), wins=sum(x < 1 for x in ratios))
        report[label] = dict(witness=witness, source_sha256=sha(src), binary_sha256=sha(exe),
                             offline_build_ms=build_ms, blocks=blocks, summary=summary)
        print(label, witness, summary, flush=True)
    (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    main(p.parse_args().out.resolve())
