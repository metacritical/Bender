"""AI-authored linked check for VM-ranked spans and their original PCs."""
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "build/bender"


def check(base):
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(base / "cache"),
               BENDER_WPO_AOT_REGIONS="1", BENDER_WPO_AOT_RANK_REGIONS="1",
               BENDER_NATIVE_LOOP_STRIP="0", BENDER_WPO_SITES="1", BENDER_JIT="off",
               BENDER_TIMESLICE="0", BENDER_AUTO_PGO_MIN_CALLS="1")
    source = base / "rank.ben"
    app = base / "app"
    report = base / "work.json"
    # Each put is an observable boundary. Earlier cold runs should yield
    # their budget to the loop body without changing the order of the puts.
    stores = [f"(put sink {i} (+ (* x {i+2}) (* y {i+2})))" for i in range(12)]
    source.write_text("\n".join([
        "(defn rank-loop [n x y sink]", *stores[:5], "(var i 0)", "(while (< i n)",
        *stores[5:], "(set i (+ i 1)))", "sink)",
        '(printf "%q" (rank-loop (scan-number ((dyn :args) 1)) 7 13 (array/new-filled 12 nil)))',
    ]) + "\n")

    def run(*argv, **options):
        proc = subprocess.run(argv, cwd=base, env={**env, **options}, capture_output=True,
                              stdin=subprocess.DEVNULL, timeout=180)
        if proc.returncode:
            raise RuntimeError((argv, proc.stdout, proc.stderr))
        return proc

    def build(*flags, notes="1"):
        proc = run(VM, "build", source, "--production", "--no-jit", "--no-incremental",
                   *flags, "-o", app, BENDER_WPO_NOTES=notes)
        log = (proc.stdout + proc.stderr).decode()
        pcs = set(map(int, re.findall(r"^wpo-machine-span \d+ rank-loop pc=(\d+)", log, re.M)))
        return pcs, (base / "app-native/native.c").read_bytes(), log

    cold, baseline, log = build()
    assert len(cold) == 12 and "legacy=missing-v2-profile" in log, log
    expected = run(VM, "--no-jit", source, "80", BENDER_NO_PROFILE="1").stdout
    assert run(app, "80", BENDER_WPO_TRAIN_VM="1").stdout == expected
    chosen, trained, log = build()
    assert "WPO feedback accepted" in log and "decision=growth-budget" in log, log
    assert chosen == set(sorted(cold)[5:11]) and "traffic=80 " in log, (chosen, cold, log)
    assert trained == build(notes="0")[1]
    for force in ("0", "1"):
        proc = run(app, "--work-profile", report, "17", BENDER_NATIVE_FORCE_DEOPT=force,
                   BENDER_NO_PROFILE="1", BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1")
        assert proc.stdout == run(VM, "--no-jit", source, "17", BENDER_NO_PROFILE="1").stdout
        data = json.loads(report.with_suffix(".json.sites.json").read_bytes())
        assert data["dropped"] == data["truncated"] == 0
        counts = {r["pc"]: (r["span_hits"], r["span_misses"]) for r in data["sites"]
                  if r["name"] == "rank-loop" and (r["span_hits"] or r["span_misses"])}
        assert counts == dict.fromkeys(chosen, (17, 0) if force == "0" else (0, 17)), counts
    assert baseline == build("--no-pgo")[1]
    print("AOT region budget: 12 candidates, 6 selected, 102 held-out hits and 102 forced refusals")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        check(Path(folder))
