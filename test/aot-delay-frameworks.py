"""Exercise both link paths and actual GPU use from the resulting images.
AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import platform
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
           BENDER_NO_PROFILE="1", BENDER_WPO_CLOSED_IMAGE="1", BENDER_JIT="off")


def run(*cmd, **settings):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, env={**ENV, **settings},
                       text=True, timeout=240, stdin=subprocess.DEVNULL)
    assert p.returncode == 0, (cmd, p.stdout[-500:], p.stderr[-1200:])
    return p.stdout + p.stderr


def incremental(work):
    # A source with generated local names detects link probes that consume
    # compiler symbols before image emission. Only the link recipe changes.
    src = ROOT / "bench/benchmarksgame/revcomp.ben"
    exe = work / "cached"
    outputs = {}
    for i, setting in enumerate("00110"):
        log = run(CLI, "build", src, "--production", "--backend", "c", "--no-jit",
                  "--no-pgo", "-o", exe, CC="/usr/bin/cc", BENDER_AOT_JOBS="2",
                  BENDER_WPO_INCREMENTAL="1", BENDER_WPO_DELAY_FRAMEWORKS=setting)
        objects = "hit" if i else "miss"
        link = "hit" if setting in outputs else "miss"
        assert log.count("wpo-cache object " + objects) == 2, log[-900:]
        assert "wpo-cache link " + link in log, log[-900:]
        files = (exe.with_suffix(".c").read_bytes(), (work / "cached-native/native.c").read_bytes())
        if not i:
            original = files
        assert original == files
        assert run("otool", "-l", exe).count("delay-init") == 5 * int(setting)
        binary = exe.read_bytes()
        assert outputs.setdefault(setting, binary) == binary
    print("PASS cache: identical C, reused objects, separate eager and delayed images")


def check(work):
    ENV["XDG_CACHE_HOME"] = str(work / "cache")
    cc = ENV.get("CC", "clang")
    run(cc, "-fobjc-arc", "-fobjc-arc-exceptions", "-Isrc/core", "-framework", "Foundation",
        "test/c/test-metal-objects.m", "-o", work / "exceptions")
    run(work / "exceptions")
    source = work / "startup.ben"
    source.write_text('(print 123)\n')
    wrapper = work / "refuse"
    wrapper.write_text('#!/bin/sh\nif [ "$1" = -dynamiclib ]; then\n'
                       '  touch "$PROBE_REFUSED"\n  exit 1\nfi\nexec "$REAL_CC" "$@"\n')
    wrapper.chmod(0o700)
    refused = work / "refused"
    for label, jobs, count in [("eager", 1, 0), ("fallback", 2, 0),
                               ("delayed", 1, 5), ("parallel", 2, 5)]:
        exe = work / label
        log = run(CLI, "build", source, "--production", "--backend", "c", "--no-jit", "--no-pgo",
                  "--no-incremental", "-o", exe, CC=str(wrapper) if label == "fallback" else cc,
                  REAL_CC=cc, PROBE_REFUSED=str(refused), BENDER_AOT_JOBS=str(jobs),
                  BENDER_WPO_DELAY_FRAMEWORKS=str(int(label != "eager")))
        assert ("scheduling 3 tasks" in log) == (jobs == 2), log[-1200:]
        if label == "fallback":
            assert refused.is_file()
        deps = run("otool", "-l", exe)
        assert deps.count("delay-init") == count, label
        for name in ["Foundation", "CoreFoundation", "Metal", "MetalPerformanceShaders",
                     "MetalPerformanceShadersGraph"]:
            assert f"/{name}.framework/" in deps, (label, name)
        assert run(exe).strip() == "123"
        if label in ("eager", "delayed"):
            for suite in ("linalg-metal", "linalg-mps", "training-mps-plan", "training-mps-full"):
                out = run(exe, "-e", f'(dofile "test/suite-{suite}.ben" :env (make-env))')
                if suite == "training-mps-full":
                    assert "MPS exact specimen qualification passed" in out, out[-500:]
                else:
                    result = re.search(r"(\d+) of (\d+) tests passed \(0 skipped\)", out)
                    assert result and result[1] == result[2] and int(result[1]) >= 40, out[-500:]
                    print(label, suite, result[1])
    incremental(work)
    print("PASS startup: eager, rejected probe, 5 deferred frameworks, parallel link and GPU execution")


if __name__ == "__main__":
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS ARM64, a delay-capable Apple linker and Metal/MPS")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
        check(Path(tmp))
