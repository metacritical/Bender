"""AI-authored actual compilation, fallback, and hard-off artifact checks."""
import argparse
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


def check_linked_policy(out, cc, call):
    flags = [*cc, "-O2", "-std=c99", "-Isrc/include", "-Isrc/conf"]
    fixture = "test/c/test-direct-jit-link.c"
    auto = out / "auto.o"
    explicit = out / "explicit.o"
    call([*flags, "-c", fixture, "-o", auto])
    call([*flags, "-DTEST_EXPLICIT_DIRECT", "-c", fixture, "-o", explicit])

    def link(launcher, runtime):
        exe = out / f"{launcher.stem}-{runtime.stem}"
        call([*cc, launcher, runtime, "-lpthread", "-o", exe])
        return exe

    runtime = out / "direct.o"
    call([*flags, "-c", "src/core/execmem.c", "-o", runtime])
    auto_exe = link(auto, runtime)
    call([auto_exe, "bound"])
    call([auto_exe, "forbid"])
    exe = link(explicit, runtime)
    call([exe, "bound"])
    call([exe, "unbound"], BENDER_JIT="off")
    try:
        call([exe, "forbid"])
    except subprocess.CalledProcessError as err:
        assert err.returncode == 1 and "rejected by the linked runtime" in err.stderr, err
    else:
        raise AssertionError("explicit startup accepted a refused binding")

    for name, policy in (("no-jit", "-DBENDER_NO_JIT"), ("fast-math", "-ffast-math"),
                         ("commit-probe", "-DBENDER_NATIVE_COMMIT_PROBE=1")):
        runtime = out / (name + ".o")
        call([*flags, policy, "-c", "src/core/execmem.c", "-o", runtime])
        call([link(auto, runtime), "unbound"])
        try:
            link(explicit, runtime)
        except subprocess.CalledProcessError as err:
            assert "bender_auto_jit_bind_direct" in err.stderr, err.stderr
        else:
            raise AssertionError("explicit launcher linked with " + policy + " runtime")
    print("linked runtime acceptance, explicit refusal, and auto fallback passed")


def main(out, linked_only):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1",
               BENDER_JIT_REPORT="1", XDG_CACHE_HOME=str(out / "cache"))

    def call(cmd, **extra):
        return subprocess.run(cmd, cwd=ROOT, env={**env, **extra}, capture_output=True,
                              stdin=subprocess.DEVNULL, text=True, check=True, timeout=120)

    cc = shlex.split(os.environ.get("CC", "cc"))
    check_linked_policy(out, cc, call)
    if linked_only:
        return
    cases = ["test-auto-jit", "test-auto-jit-race", "test-direct-loop", "test-direct-counted",
             "test-direct-loop-regions"]
    for case in cases:
        call([*cc, "-O2", "-std=c99", "-ffp-contract=off", "-frounding-math",
              "-Isrc/include", "-Isrc/conf", f"test/c/{case}.c", "build/libbender.a",
              "-lm", "-lpthread", "-ldl", "-o", out / case])
        for args in ([[], ["delay"]] if case == "test-auto-jit-race" else [[]]):
            try:
                result = call([out / case, *args])
            except subprocess.CalledProcessError as error:
                print(error.stderr)
                raise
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
    if machine in ("arm64", "x86_64"):
        check_wide_leaf(call)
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
    if machine == "arm64":
        check_third_call(out, call)
    check_images(out, call, check)


def check_wide_leaf(call):
    # Force the direct backend to materialize all 32 dirty slots. Each
    # successive operation reads its predecessor, including spilled values.
    source = """(def program (array))
(for i 0 32
  (array/push program (tuple 'addim i (max 0 (- i 1)) 1)))
(array/push program '(ret 31))
(def f (asm {:arity 1 :bytecode program}))
(repeat 300 (assert (= 32 (f 0))))
(print (f 300))"""
    vm = call([VM, "--no-jit", "-e", source])
    live = call([VM, "-e", source], BENDER_JIT_EARLY="0")
    assert live.stdout == vm.stdout == "332\n"
    assert "compiled=1 entries=45 guard-misses=1 denied=0" in live.stderr, live.stderr


def check_third_call(out, call):
    early_source = out / "third-call.ben"
    early_source.write_text('''(defn main [&]
  (def f (eval-string "(fn [x y] (+ x y x y x y x y x))"))
  (assert (= (f 300 2) 1508))
  (repeat (scan-number (os/getenv "TEST_JIT_CALLS"))
    (assert (= (f 3 2) 23))))
''')

    def check_early(cmd):
        for calls, plans, entries in ((2, 0, 0), (3, 1, 1), (4, 1, 2)):
            p = call(cmd, TEST_JIT_CALLS=str(calls), BENDER_JIT_EARLY="1")
            assert f"compiled={plans} entries={entries} guard-misses=1 denied=0" in p.stderr, p.stderr
        p = call(cmd, TEST_JIT_CALLS="3")
        assert "compiled=0 entries=0 guard-misses=1 denied=0" in p.stderr, p.stderr
        p = call(cmd, TEST_JIT_CALLS="3", BENDER_JIT="off", BENDER_JIT_EARLY="1")
        assert "auto-jit:" not in p.stderr, p.stderr

    check_early([VM, early_source])
    early_image = out / "third-call"
    call([VM, "--aot", early_source, "--jit=arm64", "-o", early_image])
    check_early([early_image])
    p = call([VM, "--no-jit", early_source], TEST_JIT_CALLS="3", BENDER_JIT_EARLY="1")
    assert "auto-jit:" not in p.stderr, p.stderr
    # Same length and endpoint instructions, different interior words.
    collision = out / "changed-code.ben"
    collision.write_text('''(defn main [&]
  (def old (eval-string "(fn [x y] (+ x y x y x y x y x))"))
  (def new (eval-string "(fn [x y] (+ x y y y x y x y x))"))
  (def a ((disasm old) :bytecode-words))
  (def b ((disasm new) :bytecode-words))
  (assert (= (length a) (length b)))
  (assert (= (first a) (first b)))
  (assert (= (last a) (last b)))
  (assert (not (deep= a b)))
  (repeat 3 (assert (= (old 3 2) 23)))
  (repeat 3 (assert (= (new 3 2) 22)))
  (assert (= (old 3 2) 23))
  (assert (= (new 3 2) 22)))
''')
    p = call([VM, collision], BENDER_JIT_EARLY="1")
    assert "compiled=2 entries=4 guard-misses=0 denied=0" in p.stderr, p.stderr


def check_images(out, call, check):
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--linked-only", action="store_true",
                        help="run the standalone launcher/runtime linkage check without a built Bender")
    args = parser.parse_args()
    if platform.system() not in {"Darwin", "Linux"}:
        raise SystemExit("direct JIT checks require a supported desktop build")
    with tempfile.TemporaryDirectory(prefix="bender-auto-jit-") as tmp:
        main(Path(tmp), args.linked_only)
