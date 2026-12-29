"""AI-authored linked pair-count checks for a native-executors Clang amalgamation build.

Run with python3 -B test/wpo-pair-count.py. WPO_MACHINE_BUILD, WPO_MACHINE_CLIBS
and CC override the build directory, runtime link libraries and Clang command.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-pair-count.ben"
COMPILER = BUILD / "bender"
SITES = {
    "pair-count": ("COUNT", 3, 2, 5, 7),
    "pair-observe": ("OBSERVE", 5, 2, 2, 2),
    "pair-sum": ("SUM", 6, 4, 2, 3),
}


def check_census(data, mode, execution, shared):
    rows = {}
    for line in data.decode().splitlines():
        if not line.startswith("pair-count-census "):
            continue
        _, name, *fields = line.split()
        if name not in SITES or name in rows:
            raise ValueError(line)
        hit, miss, shared_hit, shared_miss, ops, *retired = map(int, fields)
        _, ret_pc, _, hit_calls, miss_calls = SITES[name]
        if len(retired) != ret_pc + 1 or min(hit, miss, ops, *retired) < 0 or retired[ret_pc]:
            raise ValueError(line)
        # The scheduled pair-sum error case uses protect, which wraps the
        # call in a manually resumed private fiber even under ev/go.
        protected_miss = mode == "scheduled" and name == "pair-sum" and execution != "vm"
        if (shared_hit, shared_miss) != ((hit, miss - protected_miss) if shared else (0, 0)):
            raise ValueError((mode, execution, shared, line))
        if execution == "vm":
            if any((hit, miss, ops, *retired)):
                raise ValueError((execution, line))
        elif mode == "step":
            if hit or retired[1]:
                raise ValueError((mode, line))
        elif execution == "on" and mode == "hits":
            if (hit, miss) != (hit_calls, 0) or retired != [hit_calls] * ret_pc + [0] or ops != sum(retired):
                raise ValueError((execution, mode, line))
        elif execution == "on" and mode == "scheduled":
            if ((hit, miss, retired[1]) != (hit_calls, miss_calls, hit_calls)
                    or min(retired[:ret_pc]) < hit_calls):
                raise ValueError((execution, mode, line))
        else:
            # Fallback can re-enter the ordinary executor after MKTUP.
            # Only the pair-count frame can retire the removed constructor.
            calls = {"hits": hit_calls, "misses": miss_calls, "scheduled": hit_calls + miss_calls}[mode]
            if (hit, miss, retired[1]) != (0, calls, 0):
                raise ValueError((execution, mode, line))
        rows[name] = (hit, miss)
    if rows.keys() != SITES.keys():
        raise ValueError(data)
    return rows


def image_source(path):
    # mkimage can emit core registry names in hash-table traversal order.
    # The launcher looks up each name independently; retain all names and
    # compare every other byte of the driver, including its image data.
    return re.sub(rb"(?m)(^static const char \*bender_aot_names\[\] = \{\n)"
                  rb'((?:  "[^"\n]*",\n)*)(?=^};$)',
                  lambda m: m[1] + b"".join(sorted(m[2].splitlines(keepends=True))),
                  path.read_bytes())


def qualify(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_SHARED_STACKS="0",
               BENDER_EXECUTOR_LEAF_MIN_CALLS="0", BENDER_WPO_AOT_MACHINE="1",
               BENDER_WPO_PGO="1", BENDER_WPO_INCREMENTAL="0", BENDER_WPO_SITES="1",
               XDG_CACHE_HOME=str(work / "cache"))
    flags = [*shlex.split(os.environ.get("CC", "clang")), "-std=c99", "-O3", "-fno-trapping-math",
             "-ffp-contract=off", "-UNDEBUG", "-I", BUILD, "-I", ROOT / "src/include",
             "-I", ROOT / "src/conf"]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))]

    def run(*argv, **settings):
        proc = subprocess.run(argv, cwd=work, env={**env, **settings}, stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=180)
        if proc.returncode:
            raise RuntimeError((argv, proc.stdout[-3000:], proc.stderr[-6000:]))
        return proc

    def generate(name, enabled):
        image = work / name
        pair_count = {} if enabled is None else {"BENDER_WPO_PAIR_COUNT": enabled}
        # With -c the CLI only emits source. Its default probe can inspect a
        # different header than the one in BUILD used to compile that source.
        result = run(COMPILER, "--aot", SOURCE, "--native", "--no-jit", "--no-auto-pgo",
                     "--native-telemetry", "-c", "-o", image, BENDER_NATIVE_EXECUTORS="1",
                     BENDER_WPO_NOTES="1", BENDER_HASHSEED="wpo-pair-count", **pair_count)
        log = (result.stdout + result.stderr).decode()
        plans = re.findall(r"^wpo-machine-pair-count (\d+) (\S+) return=(\d+) length=(\d+)$",
                           log, re.M)
        expected = {name: (ret, length) for name, (_, ret, length, _, _) in SITES.items()}
        if enabled != "1":
            expected = {}
        if bool(re.search(r"^wpo-pair-count-refused \d+ pair-escape ", log, re.M)) != (enabled == "1"):
            raise ValueError(f"missing or unexpected pair escape diagnosis in {image}")
        actual = {name: (int(ret), int(length)) for _, name, ret, length in plans}
        ids = {name: ident for ident, name, _, _ in plans}
        if actual != expected or len(plans) != len(expected) or len(set(ids.values())) != len(expected):
            raise ValueError((image, actual, expected, log[-4000:]))
        generated = work / f"{name}-native"
        native = (generated / "native.c").read_text()
        for pattern in (r"^#define NX_PAIR_COUNT_FRAME_(\d+) 1$",
                        r"^static .* int nx_pair_count_(\d+)\(BenderFiber \*f, BenderFuncDef \*d, Bender \*s\)"):
            if sorted(re.findall(pattern, native, re.M)) != sorted(ids.values()):
                raise ValueError(f"missing or duplicate pair-count bodies in {image}: {pattern}")
        return image, generated, ids

    modes = {"hits": (), "misses": ("misses",), "step": ("step",)}
    verify = dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
    oracle = {mode: run(COMPILER, "--no-jit", SOURCE, *args, **verify).stdout
              for mode, args in modes.items()}
    for mode, output in oracle.items():
        if not output.endswith(f"pair-count {mode} parity\n".encode()):
            raise ValueError((mode, output))

    off, off_generated, _ = generate("off", "0")
    # Use identical output paths and require the second emission to recreate
    # the files, so caches or path-dependent comments cannot skew the diff.
    disabled_driver = off.with_suffix(".c").rename(work / "disabled.c")
    disabled_native = off_generated.rename(work / "disabled-native")
    unset, unset_generated, _ = generate("off", None)
    if image_source(disabled_driver) != image_source(unset.with_suffix(".c")):
        raise ValueError("pair count disabled and unset produced different image C")
    off_sources = {p.relative_to(disabled_native): p.read_bytes() for p in disabled_native.rglob("*.c")}
    unset_sources = {p.relative_to(unset_generated): p.read_bytes() for p in unset_generated.rglob("*.c")}
    if off_sources != unset_sources:
        raise ValueError("pair count disabled and unset produced different native C")
    if (disabled_native / "native-executors.txt").read_bytes() != (
            unset_generated / "native-executors.txt").read_bytes():
        raise ValueError("pair count disabled and unset produced different executor manifests")
    run(*flags, "-DBENDER_AOT_NATIVE_INIT", disabled_driver, disabled_native / "native.c",
        *libs, "-o", off)
    on, generated, ids = generate("on", "1")
    # Exercise each preprocessor gate separately. Keep the generated source
    # unchanged so a missing guard in any emitted definition is visible.
    for option in (None, "-DBENDER_NATIVE_COMMIT_PROBE=1", "-DBENDER_NATIVE_RETIRE_HOOK(P)=((void)0)",
                   "-Dbender_native_poll=custom_poll", "-U__clang__"):
        text = run(*flags, *([option] if option else []), "-E", generated / "native.c").stdout
        if (b"nx_pair_count_" in text) != (option is None):
            raise ValueError(f"unexpected pair frame eligibility with {option}")
    tags = []
    members = []
    for name, (prefix, _, _, _, _) in SITES.items():
        ident = ids[name]
        tags.append(f"-D{prefix}_TAG=nx_{ident}")
        members.extend((f"-D{prefix}_CODE=nx_{ident}_code", f"-D{prefix}_BODY=nx_pair_count_{ident}"))
    witness = ROOT / "test/c/wpo-pair-count-census.c"
    vm = work / "force-vm"
    for exe in (on, vm):
        # The embedded image requires native_init even when the registry refuses every body.
        control = ["-DPAIR_COUNT_VM"] if exe == vm else []
        run(*flags, "-I", generated, "-DBENDER_AOT_NATIVE_INIT", *control, *tags,
            on.with_suffix(".c"), witness, *libs, "-o", exe)

    forced = dict(BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")

    def parity(mode, args, expected, settings, shared=False):
        for execution, exe, control in (("off", off, {}), ("on", on, {}),
                                        ("vm", vm, {}), ("deopt", on, forced)):
            proc = run(exe, *args, **verify, **settings, **control)
            if proc.stdout != expected:
                raise ValueError((execution, mode, shared, proc.stdout, expected))
            if execution != "off":
                rows = check_census(proc.stderr, mode, execution, shared)
                stack = "shared" if shared else "private"
                print(execution, mode, stack, "pair-count hits/misses:", rows)

    for mode, args in modes.items():
        parity(mode, args, oracle[mode], {})
    expected = oracle["hits"] + oracle["misses"] + b"pair-count scheduled parity\n"
    for shared in (False, True):
        settings = dict(BENDER_TIMESLICE="1", BENDER_SHARED_STACKS=str(int(shared)),
                        BENDER_NUM_THREADS="1")
        result = run(COMPILER, "--no-jit", SOURCE, "scheduled", **verify, **settings)
        if result.stdout != expected:
            raise ValueError(("scheduled interpreter", shared, result.stdout, expected))
        parity("scheduled", ("scheduled",), expected, settings, shared)

    frame = work / "frame"
    frame_source = ROOT / "test/c/wpo-pair-count-frame.c"
    frame_flags = [*flags, "-I", generated, "-iquote", ROOT / "src/core", *members]
    run(*frame_flags, frame_source, *libs, "-o", frame)
    print(run(frame, **verify).stdout.decode().strip())

    # Install the real PUSH2 checkpoint hook in the runtime, leaving the
    # emitted native body unchanged so its runtime guard must refuse.
    hooked = work / "hooked.o"
    hook = ("-DBENDER_NATIVE_PRIVATE_GATE_HOOK(F,S,P)=do { "
            "extern void pair_count_checkpoint(BenderFiber *, int, int); "
            "pair_count_checkpoint(F,S,P); } while (0)")
    run(*flags, "-O0", "-DBENDER_NATIVE_EXECUTORS", hook, "-c", BUILD / "c/bender.c", "-o", hooked)
    run(*frame_flags, "-DPAIR_COUNT_CHECKPOINT", frame_source, hooked, *libs[1:], "-o", frame)
    print(run(frame, **verify).stdout.decode().strip())


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-pair-count-", dir=ROOT.parent) as folder:
        qualify(Path(folder).resolve())
