"""AI-authored ARM64 JIT audit for fiber entry and the million-fiber wave."""

import argparse
import json
import os
from pathlib import Path
import platform
import re
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
WAVE = runpy.run_path(str(HERE / "run.py"))
N = 1_000_000
ORIGINAL = WAVE["WORKLOAD"]
VM = WAVE["REPO"] / "build/bender"
HOP = "(ev/go (fn [] (ev/give downstream (+ 1 (ev/take up)))))"
DIAGNOSTIC_HOP = """(ev/go (fn []
    (def token (ev/take up))
    (def seed (band token 255))
    (ev/give downstream (+ 1 (+ (- token seed) (payload seed))))))"""
ROOT_PROBE = """(def task (if (os/getenv "FIBER_JIT_CALL") (fn [x] (payload x)) payload))
(var total 0)
(for i 0 4096 (+= total (resume (fiber/new task) (band i 255))))
(assert (= total 522240))
(print total)
"""


def audit(stderr):
    lines = re.findall(r"^auto-jit: (.*)$", stderr, re.MULTILINE)
    assert len(lines) == 1, stderr
    return {k: v if k == "backend" else int(v)
            for k, v in (field.split("=") for field in lines[0].split())}


def payload():
    # A normal closed leaf containing 24 dynamic arithmetic operations.
    # Its value equals the input exactly on the bounded integers we use.
    expression = "x"
    for op in ("+", "-") * 12:
        expression = f"({op} {expression} x)"
    return f"(defn payload [x] {expression})\n"


def run(out, blocks, size):
    out.mkdir(parents=True, exist_ok=False)
    text = ORIGINAL.read_text()
    assert text.count(HOP) == 1
    diagnostic = out / "wave-payload.ben"
    diagnostic.write_text(payload() + text.replace(HOP, DIAGNOSTIC_HOP))
    root = out / "root-entry.ben"
    root.write_text(payload() + ROOT_PROBE)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "FIBER_JIT_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_LANES="0", BENDER_JIT_REPORT="1")
    roots = {}
    for name, settings in (("fiber-entry", {}), ("call-inside-fiber", {"FIBER_JIT_CALL": "1"})):
        result = subprocess.run([VM, root], cwd=WAVE["REPO"], env=env | settings,
                                check=True, capture_output=True, text=True, timeout=60)
        assert result.stdout == "522240\n"
        roots[name] = audit(result.stderr)
    assert roots["fiber-entry"]["compiled"] == roots["fiber-entry"]["entries"] == 0
    assert roots["call-inside-fiber"]["compiled"] == 1
    assert roots["call-inside-fiber"]["entries"] == 4096 - 255

    report = {"authorship": "AI-authored ARM64 JIT fiber audit",
              "platform": platform.platform(), "before": WAVE["host"](),
              "runtime_sha256": WAVE["sha256"](VM), "hops": size,
              "original_sha256": WAVE["sha256"](ORIGINAL),
              "payload_sha256": WAVE["sha256"](diagnostic),
              "root_probe_sha256": WAVE["sha256"](root),
              "root_probes": roots, "audits": {}, "pairs": {"original": [], "payload": []}}

    def save():
        (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")

    def trial(source, mode, block, witness=False):
        cmd = [VM, *(["--no-jit"] if mode == "off" else []), source, size]
        options = {"BENDER_JIT_REPORT": "1"} if witness else {}
        row = WAVE["trial"](size, "off", block, "bender", binaries=out, command=cmd, extra=options)
        if not row["ok"]:
            report["failure"] = row
            save()
            raise RuntimeError(f"wave refused or failed; see {out / 'receipt.json'}")
        return row

    workloads = {"original": ORIGINAL, "payload": diagnostic}
    for name, source in workloads.items():
        on = trial(source, "on", 0, witness=True)
        off = trial(source, "off", 0, witness=True)
        counters = audit(on["stderr"])
        assert counters["backend"] == "arm64" and counters["denied"] == counters["worker-entries"] == 0
        assert "auto-jit:" not in off["stderr"]
        if name == "original":
            assert counters["compiled"] == counters["entries"] == 0
        else:
            assert counters["compiled"] == 1 and counters["entries"] == size - 255
            assert counters["guard-misses"] == 0
        report["audits"][name] = {"on": counters, "off": "hard --no-jit", "output": on["stdout"]}
        save()

    aot = out / "wave-aot-witness"
    cmd = [VM, "--aot", ORIGINAL, "--native", "--native-telemetry", "--no-auto-pgo", "--no-jit", "-o", aot]
    settings = {"BENDER_TOOLS": str(WAVE["REPO"] / "tools"), "BENDER_NATIVE_EXECUTORS": "1",
                "XDG_CACHE_HOME": str(out / "cache")}
    with (out / "aot-build.log").open("w") as log:
        subprocess.run(cmd, cwd=WAVE["REPO"], env=env | settings, check=True, timeout=180,
                       stdout=log, stderr=subprocess.STDOUT)
    profile = out / "aot-work.json"
    witness = WAVE["trial"](size, "off", 0, "bender", binaries=out,
                           command=[aot, "--work-profile", profile, size])
    assert witness["ok"], witness
    work = json.loads(profile.read_text())["deterministic"]
    assert work["native_entries"] == 0, work
    report["aot_witness"] = {"compiled_image_sha256": WAVE["sha256"](aot),
                             "native_entries": work["native_entries"], "output": witness["stdout"]}
    save()

    for block in range(blocks):
        order = tuple(workloads) if block % 2 == 0 else tuple(reversed(workloads))
        for name in order:
            modes = ("off", "on") if block % 2 == 0 else ("on", "off")
            report["pairs"][name].append({mode: trial(workloads[name], mode, block) for mode in modes})
            save()
    report["summary"] = {name: WAVE["summarize"](rows) for name, rows in report["pairs"].items() if rows}
    report["after"] = WAVE["host"]()
    save()
    print(json.dumps({key: report[key] for key in ("root_probes", "audits", "aot_witness", "summary")}, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--blocks", type=int, choices=range(9), default=6)
    parser.add_argument("--size", type=int, default=N)
    args = parser.parse_args()
    if (platform.system(), platform.machine()) != ("Darwin", "arm64") or not 256 <= args.size <= N:
        parser.error("requires arm64 macOS and 256 through 1,000,000 fibers")
    run(args.output.resolve(), args.blocks, args.size)
