"""AI-authored actual compilation, fallback, and hard-off artifact checks."""
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "build/bender"
SRC = ROOT / "test/fixtures/auto-jit.ben"


def main(out):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1",
               BENDER_JIT_REPORT="1", XDG_CACHE_HOME=str(out / "cache"))

    def call(cmd, **extra):
        return subprocess.run(cmd, cwd=ROOT, env={**env, **extra}, capture_output=True,
                              text=True, check=True, timeout=120)

    cc = shlex.split(os.environ.get("CC", "cc"))
    for case in ["test-auto-jit", "test-auto-jit-race", "test-direct-loop"]:
        call([*cc, "-O2", "-std=c99", "-ffp-contract=off", "-frounding-math",
              "-Isrc/include", "-Isrc/conf", f"test/c/{case}.c", "build/libbender.a",
              "-lm", "-lpthread", "-ldl", "-o", out / case])
        result = call([out / case])
        print(result.stdout.strip() or result.stderr.strip())
    expected = "10891264\n"
    def check(cmd, active, **extra):
        p = call(cmd, **extra)
        assert p.stdout == expected, p.stdout
        if active:
            m = re.search(r"auto-jit: compiled=(\d+) entries=(\d+) guard-misses=(\d+) denied=0", p.stderr)
            assert m and all(int(n) > 0 for n in m.groups()), p.stderr
        else:
            assert "auto-jit:" not in p.stderr, p.stderr

    check([VM, SRC], True)
    check([VM, "--no-jit", SRC], False)
    machine = re.search(r"backend=(arm64|x86_64|x86) ", call([VM, SRC]).stderr)[1]
    exe = out / "explicit"
    call([VM, "--aot", SRC, "--jit=" + machine, "-o", exe])
    check([exe], True)
    for other in {"arm64", "x86", "x86_64"} - {machine}:
        wrong = out / ("wrong-" + other)
        try:
            call([VM, "--aot", SRC, "--jit=" + other, "-o", wrong])
        except subprocess.CalledProcessError as err:
            assert "Explicit direct JIT backend" in err.stderr and not wrong.exists(), err.stderr
        else:
            raise AssertionError("accepted mismatched ABI: " + other)
    for label, flags in (("plain", []), ("native", ["--native"]), ("pgo", ["--native", "--pgo", ""])):
        for on in (True, False):
            exe = out / f"{label}-{on}"
            call([VM, "--aot", SRC, *flags, *([] if on else ["--no-jit"]), "-o", exe])
            check([exe], on)
            if on:
                check([exe], False, BENDER_JIT="off")
            else:
                assert "aj_enter" not in call(["nm", exe]).stdout
                assert "bender-auto-jit.h" not in exe.with_suffix(".c").read_text()
    # No-JIT seals Bender's prior executable-memory FFI capability too,
    # including newly launched language threads. Ordinary eval still works.
    fixture = out / "denial.ben"
    fixture.write_text('''(defn blocked [] (try (do (unsafe/exec-alloc 1) false)
  ([e] (= e "operation forbidden by sandbox"))))
(defn main [&] (assert (blocked)) (assert (thread/join (thread/new blocked))) (print (eval-string "(+ 3 4)")))
''')
    exe = out / "denied"
    call([VM, "--aot", fixture, "--no-jit", "-o", exe])
    assert call([exe], BENDER_JIT="clang").stdout == "7\n"
    workers = ROOT / "test/fixtures/auto-jit-workers.ben"
    for policy in ("--jit=auto", "--no-jit"):
        exe = out / ("workers-" + policy[2:])
        call([VM, "--aot", workers, "--native", "--no-auto-pgo", policy, "-o", exe])
        for route in ("threads", "event", "pool", "lanes"):
            no_jit = policy == "--no-jit"
            p = call([exe], BENDER_LANES="0", AUTO_JIT_TEST_ROUTE=route,
                     **({"AUTO_JIT_TEST_DENY": "1"} if no_jit else {}))
            assert p.stdout == route + "\n", p
            if no_jit:
                assert "auto-jit:" not in p.stderr
            else:
                m = re.search(r"compiled=(\d+) entries=(\d+) guard-misses=(\d+) denied=0 workers=(\d+) worker-entries=(\d+)", p.stderr)
                assert m, p.stderr
                plans, entries, misses, threads, worker_entries = map(int, m.groups())
                assert plans == 1 and entries == worker_entries and misses and threads and worker_entries, p.stderr
                if route == "threads":
                    assert threads == 4, p.stderr
                print(f"{route}: {threads} worker(s), {worker_entries} native entries")
    print("source, AOT, native AOT, replayed PGO, and hard-off images passed")


if __name__ == "__main__":
    if platform.system() not in {"Darwin", "Linux"}:
        raise SystemExit("direct JIT checks require a supported desktop build")
    with tempfile.TemporaryDirectory(prefix="bender-auto-jit-") as tmp:
        main(Path(tmp))
