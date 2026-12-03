"""AI-authored actual backend, worker, and deployment tests (macOS arm64)."""
import argparse
import os
from pathlib import Path
import platform
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "build/bender"
FIX = ROOT / "test/fixtures"


def main(out, tcc, orc):
    env = {"PATH": "/usr/bin:/bin", "LC_ALL": "C", "HOME": str(out),
           "BENDER_NO_PROFILE": "1", "BENDER_TOOLS": str(ROOT / "tools"), "BENDER_JIT_REPORT": "1",
           "BENDER_NATIVE_EXECUTORS": "1", "BENDER_LANES": "0", "XDG_CACHE_HOME": str(out / "profile")}

    def run(cmd, *, fail=None, **settings):
        p = subprocess.run(cmd, cwd=ROOT, env={**env, **settings}, capture_output=True, text=True, timeout=120)
        if fail:
            assert p.returncode and fail in p.stderr, p
        elif p.returncode:
            raise RuntimeError(f"{cmd}: {p.returncode}: {p.stderr}")
        return p

    for backend in ("arm64", "tinycc", "clang", *(["orc"] if orc else [])):
        link = ["--jit-tcc-lib", tcc] if backend == "tinycc" else []
        if backend == "orc":
            link = ["--jit-orc-prefix", orc]
        select = [f"--jit={backend}", *link]
        if backend != "arm64":
            oracle = out / f"frame-{backend}"
            macro = "BENDER_JIT_LLVM_ORC" if backend == "orc" else f"BENDER_JIT_C_{backend.upper()}"
            orc_link = ["-I", orc / "include", orc / "lib/libLLVM.dylib",
                        "-Xlinker", "-rpath", "-Xlinker", orc / "lib"] if backend == "orc" else []
            run(["cc", f"-D{macro}", "-O2", "-std=c99", "-ffp-contract=off",
                 "-Ibuild", "test/c/test-jit-c-leaf.c", "build/libbender.a",
                 *([tcc] if backend == "tinycc" else []), *orc_link, "-o", oracle])
            print(run([oracle]).stdout.strip())
        for shape, flags in (("plain", []), ("native", ["--native"]), ("pgo", ["--native", "--pgo", ""])):
            pgo = [] if shape == "pgo" else ["--no-auto-pgo"]
            exe = out / f"{backend}-{shape}"
            run([VM, "--aot", FIX / "auto-jit.ben", *flags, *pgo, *select, "-o", exe])
            p = run([exe])
            assert p.stdout == "10891264\n" and f"backend={backend}" in p.stderr, p
            assert "compiled=1 entries=3841 guard-misses=2 denied=0" in p.stderr, p
            disabled = run([exe], BENDER_JIT="off")
            assert disabled.stdout == p.stdout and "auto-jit:" not in disabled.stderr
        exe = out / f"{backend}-workers"
        run([VM, "--aot", FIX / "auto-jit-workers.ben", "--native", "--no-auto-pgo", *select, "-o", exe])
        for route in ("threads", "event", "pool", "lanes"):
            p = run([exe], AUTO_JIT_TEST_ROUTE=route)
            assert p.stdout == route + "\n" and "auto-jit: compiled=1 " in p.stderr
            assert f"backend={backend}" in p.stderr and re.search(r"worker-entries=[1-9]\d*", p.stderr)
        print(backend, "passed ordinary AOT, native AOT, PGO, and four worker routes")

    src = FIX / "auto-jit.ben"
    run([VM, "--aot", src, "--jit=tinycc", "-o", out / "missing"], fail="requires --jit-tcc-lib")
    run([VM, "--aot", src, "--jit=clang", "--no-jit", "-o", out / "conflict"], fail="conflicting JIT")
    exe = out / "hard-off"
    run([VM, "--aot", src, "--native", "--no-jit", "-o", exe])
    assert "aj_enter" not in run(["nm", exe]).stdout and "tcc_compile_string" not in run(["nm", exe]).stdout
    assert "auto-jit:" not in run([exe], BENDER_JIT="clang").stderr


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--tinycc", required=True, type=Path, help="pinned static TinyCC archive")
    p.add_argument("--orc-prefix", type=Path, help="optional LLVM development prefix")
    a = p.parse_args()
    if (platform.system(), platform.machine()) != ("Darwin", "arm64"):
        p.error("requires arm64 macOS")
    with tempfile.TemporaryDirectory(prefix="bender-jit-backends-") as tmp:
        main(Path(tmp), a.tinycc.resolve(strict=True), a.orc_prefix.resolve(strict=True) if a.orc_prefix else None)
