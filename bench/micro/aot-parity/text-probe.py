"""AI-authored same-AOT-image diagnostic for direct formatting and hex round-trip costs."""
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def run(out):
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    text = (HERE.parent / "upstream/bender/perf.ben").read_text()
    def fragment(start, end):
        a = text.index(start)
        return text[a:text.index(end, a)]
    original = fragment("(defn printfd ", "# ----")
    line = '(buffer/push-string buf (string/format "%d %d\\n" i (+ i 1)))'
    assert original.count(line) == 1
    direct = original.replace("(defn printfd ", "(defn printfd-direct ").replace(
        line, '(buffer/format buf "%d %d\\n" i (+ i 1))')
    src = out / "text.ben"
    src.write_text(fragment("(def NITER ", "# ----") + fragment("(defn parseintperf ", "# ----") +
                   fragment("(def print-path ", "(defn printfd ") + original + direct +
                   (HERE / "text-probe.ben").read_text())
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_TOOLS=str(ROOT / "tools"))
    image = out / "text"
    cmd = [ROOT / "build/bender", "--aot", src, "--native", "--no-auto-pgo", "-o", image]
    with (out / "build.log").open("w") as log:
        subprocess.run(cmd, env=env, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)
    ref = b"".join(f"{i} {i+1}\n".encode() for i in range(1, 100001))
    def launch(arm, **opts):
        t = time.monotonic()
        p = subprocess.run([image], cwd=ROOT, env=dict(env, TEXT_ARM=arm, **opts),
                           text=True, capture_output=True, check=True, timeout=60)
        wall = time.monotonic()-t
        rows = dict((r.split(",")[1],float(r.split(",")[2])) for r in p.stdout.splitlines() if r.startswith("bender,"))
        assert set(rows)==({"full","format_and_check","scan_and_check"} if arm=="parse" else {arm}),rows
        return dict(warm_ms=rows, process_s=wall)
    for arm in ("original","direct"):
        path = out / (arm+".txt")
        launch(arm, BENDER_MICRO_CHECK_FILE=str(path))
        assert path.read_bytes()==ref,arm
    blocks = []
    for i in range(6):
        order = ("original","direct") if i%2==0 else ("direct","original")
        blocks.append({arm: launch(arm) for arm in order})
    phases = [launch("parse") for _ in range(3)]
    receipt = dict(authorship="AI-authored native-AOT text path diagnostic", source_sha256=hashlib.sha256(src.read_bytes()).hexdigest(),
                   print_bytes=len(ref), print_sha256=hashlib.sha256(ref).hexdigest(), blocks=blocks, parse=phases,
                   median_warm_ms={arm:statistics.median(b[arm]["warm_ms"][arm] for b in blocks)
                                   for arm in ("original","direct")})
    (out / "text.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print("warm print ms:",receipt["median_warm_ms"],"independent parse probes:",phases)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
