"""Check whole-unit selection, actual machine span hits and VM replay.
AI-authored by OpenAI GPT-6.3 Astra. Requires the Clang AOT machine build.
"""
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-aot-local-numbers.ben"


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(work / "cache"),
               BENDER_WPO_SITES="1", BENDER_NATIVE_LOOP_STRIP="0", BENDER_JIT="off",
               BENDER_TIMESLICE="0", BENDER_NO_PROFILE="1", BENDER_WPO_NOTES="1")
    app = work / "app"
    report = work / "work.json"

    def run(*argv, **settings):
        p = subprocess.run(argv, env={**env, **settings}, capture_output=True,
                           stdin=subprocess.DEVNULL, cwd=work, timeout=180)
        if p.returncode:
            raise RuntimeError((argv, p.stdout[-2000:], p.stderr[-3000:]))
        return p.stdout, p.stderr

    expected, _ = run(VM, "--no-jit", SOURCE, "17")
    for local, machine, loops in ("000", "100", "010", "110", "101", "011", "111"):
        output = run(VM, "build", SOURCE, "--production", "--no-pgo", "--no-jit",
                     "--no-incremental", "-o", app, BENDER_WPO_LOCAL_NUMBERS=local,
                     BENDER_WPO_AOT_LOCAL_NUMBERS=machine, BENDER_WPO_LOOP_NUMBERS=loops)
        log = b"\n".join(output).decode()
        code = (work / "app-native/native.c").read_bytes()
        enabled = local == machine == "1"
        pcs = set(map(int, re.findall(r"^wpo-machine-span \d+ local-work pc=(\d+)", log, re.M)))
        guarded = int(enabled and loops == "1")
        assert code.count(b"/* WPO guarded loop arithmetic */") == guarded, log
        assert len(pcs) == code.count(b"/* WPO local binary64 storage */") == (2 if enabled else 0) + guarded, log
        for force in ("0", "1"):
            actual, _ = run(app, "--work-profile", report, "17", BENDER_NATIVE_FORCE_DEOPT=force,
                            BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
            assert expected == actual, (expected, actual)
            data = json.loads(report.with_suffix(".json.sites.json").read_text())
            assert data["dropped"] == data["truncated"] == 0
            counts = {r["pc"]: (r["span_hits"], r["span_misses"]) for r in data["sites"]
                      if r["name"] == "local-work" and (r["span_hits"] or r["span_misses"])}
            assert counts == dict.fromkeys(pcs, (17, 0) if force == "0" else (0, 17)), counts
            print("local", local, "machine", machine, "loops", loops, "force", force, counts)

    mixed = SOURCE.with_name("wpo-aot-loop-numbers.ben")
    expected, _ = run(VM, "--no-jit", mixed)
    output = run(VM, "build", mixed, "--production", "--no-pgo", "--no-jit",
                 "--no-incremental", "-o", app, BENDER_WPO_LOCAL_NUMBERS="1",
                 BENDER_WPO_AOT_LOCAL_NUMBERS="1", BENDER_WPO_LOOP_NUMBERS="1")
    log = b"\n".join(output).decode()
    pcs = set(map(int, re.findall(r"^wpo-machine-span \d+ accumulate pc=(\d+)", log, re.M)))
    guarded = set(map(int, re.findall(r"^wpo-loop-guards \d+ accumulate pc=(\d+)", log, re.M)))
    assert len(pcs) == 2 and len(guarded) == 1 and guarded < pcs, log
    for force in ("0", "1"):
        actual, _ = run(app, "--work-profile", report, BENDER_NATIVE_FORCE_DEOPT=force,
                        BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
        assert actual == expected
        data = json.loads(report.with_suffix(".json.sites.json").read_text())
        assert data["dropped"] == data["truncated"] == 0
        counts = {r["pc"]: (r["span_hits"], r["span_misses"]) for r in data["sites"]
                  if r["name"] == "accumulate" and (r["span_hits"] or r["span_misses"])}
        assert counts == {pc: (0, 3) if force == "1" else (2, 1) if pc in guarded else (3, 0)
                          for pc in pcs}, counts
        print("recurrence and overloaded operand", force, counts)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        check(Path(folder))
