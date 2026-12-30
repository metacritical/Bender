"""AI-authored linked joined LEN regression; requires a native-executors Clang build.

Run with python3 -B test/wpo-aot-join-length.py. WPO_MACHINE_BUILD,
WPO_MACHINE_CLIBS and CC override the build, runtime libraries and compiler.
"""
import os
from pathlib import Path
import re
import runpy
import shlex
import subprocess
import tempfile


JOIN_TEST = runpy.run_path(str(Path(__file__).with_name("wpo-aot-join.py")))
ROOT, BUILD, COMPILER = (JOIN_TEST[key] for key in ("ROOT", "BUILD", "COMPILER"))
image_source = runpy.run_path(str(ROOT / "test/wpo-pair-count.py"))["image_source"]
SOURCE = ROOT / "test/fixtures/wpo-aot-join-length.ben"
WITNESS = ROOT / "test/c/wpo-aot-join-length-census.c"
# Fallthrough starts at PC 1. The taken arm starts just after the jump over it.
# The two constructor PCs are retired only by a successful join frame.
SITES = {
    "get-join": ("GET", 10, 5, (2, 6), 1),
    "length-join": ("LENGTH", 11, 6, (3, 8), 2),
    "mixed-join": ("MIXED", 21, 7, (4, 10), 2),
}
MODES = {"hits": (), "misses": ("misses",), "step": ("step",)}


def check_census(data, ids, mode, execution):
    rows = {}
    for line in data.decode().splitlines():
        if not line.startswith("join-length-census "):
            continue
        _, name, *counts = line.split()
        if name not in ids or name in rows:
            raise ValueError(line)
        hits, misses, ops, *pcs = map(int, counts)
        _, ret, target, constructors, calls_per_arm = SITES[name]
        if len(pcs) != ret + 1 or min(hits, misses, ops, *pcs) < 0 or pcs[ret]:
            raise ValueError(line)
        if execution == "vm":
            if any((hits, misses, ops, *pcs)):
                raise ValueError((execution, mode, line))
        elif mode == "hits" and execution != "deopt":
            expected = [0] * (ret + 1)
            for path in ((0, *range(1, target), *range(constructors[1] + 2, ret)),
                         (0, *range(target, ret))):
                for pc in path:
                    expected[pc] += calls_per_arm
            if (hits, misses, ops, pcs) != (2 * calls_per_arm, 0, sum(expected), expected):
                raise ValueError((execution, mode, line, expected))
        else:
            # Fallback may re-enter a general executor inside the function.
            # A refused join cannot retire entry or the eliminated MKTUPs.
            if hits or any(pcs[pc] for pc in (0, *constructors)):
                raise ValueError((execution, mode, line))
            expected = {"hits": 2 * calls_per_arm, "misses": 2 * (name != "get-join"),
                        "step": int(name == "mixed-join")}
            allowed = {0, expected[mode]} if mode == "step" else {expected[mode]}
            if misses not in allowed:
                raise ValueError((execution, mode, line))
        rows[name] = (hits, misses, ops)
    if rows.keys() != ids.keys():
        raise ValueError(data)
    return rows


def qualify(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_SHARED_STACKS="0",
               BENDER_EXECUTOR_LEAF_MIN_CALLS="0", BENDER_WPO_AOT_MACHINE="1",
               BENDER_WPO_PAIR_JOINS="1", BENDER_WPO_PGO="1", BENDER_WPO_INCREMENTAL="0",
               BENDER_WPO_SITES="1", BENDER_HASHSEED="wpo-aot-join-length",
               XDG_CACHE_HOME=str(work / "cache"))
    flags = [*shlex.split(os.environ.get("CC", "clang")), "-std=c99", "-O3",
             "-fno-trapping-math", "-ffp-contract=off", "-UNDEBUG",
             "-DBENDER_AOT_NATIVE_INIT", "-I", BUILD, "-I", ROOT / "src/include",
             "-I", ROOT / "src/conf"]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))]

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings}, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError((argv, result.stdout[-3000:], result.stderr[-6000:]))
        return result

    def generate(name, length=None, **settings):
        image = work / name
        length_setting = {} if length is None else {"BENDER_WPO_JOIN_LENGTH": length}
        result = run(COMPILER, "--aot", SOURCE, "--native", "--no-jit", "--no-auto-pgo",
                     "--native-telemetry", "-c", "-o", image, BENDER_NATIVE_EXECUTORS="1",
                     **length_setting, **settings)
        log = (result.stdout + result.stderr).decode()
        plans = re.findall(r"^wpo-machine-join (\d+) (\S+) return=(\d+) fields=2 sites=2$", log, re.M)
        expected = {}
        if settings.get("BENDER_WPO_PAIR_JOINS") != "0" and settings.get("BENDER_WPO_AOT_MACHINE") != "0":
            expected = {k: v[1] for k, v in SITES.items() if length == "1" or k == "get-join"}
        actual = {label: int(ret) for _, label, ret in plans}
        ids = {label: ident for ident, label, _ in plans}
        if actual != expected or len(plans) != len(expected) or len(set(ids.values())) != len(expected):
            raise ValueError((name, actual, expected, log[-4000:]))
        generated = work / f"{name}-native"
        native = (generated / "native.c").read_text()
        manifest = dict(line.split(" ", 1) for line in
                        (generated / "native-executors.txt").read_text().splitlines())
        if (sorted(re.findall(r"^#define NX_JOIN_FRAME_(\d+) 1$", native, re.M)) != sorted(ids.values())
                or any(manifest.get(ident) != label for label, ident in ids.items())):
            raise ValueError(f"missing, duplicate or unregistered join bodies in {name}")
        return image, generated, ids

    verify = dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
    oracle = {mode: run(COMPILER, "--no-jit", SOURCE, *args, **verify).stdout
              for mode, args in MODES.items()}
    for mode, output in oracle.items():
        if not output.endswith(f"join length {mode} parity\n".encode()):
            raise ValueError((mode, output))

    def link_and_check(image, generated, ids, execution, **settings):
        exe = work / execution
        tags = [f"-D{SITES[label][0]}_TAG=nx_{ident}" for label, ident in ids.items()]
        control = ["-DJOIN_LENGTH_FORCE_VM"] if execution == "vm" else []
        unit = WITNESS if ids else generated / "native.c"
        run(*flags, "-I", generated, *tags, *control, image.with_suffix(".c"), unit, *libs, "-o", exe)
        for mode, args in MODES.items():
            result = run(exe, *args, **verify, **settings)
            if result.stdout != oracle[mode]:
                raise ValueError((execution, mode, result.stdout, oracle[mode]))
            if ids:
                rows = check_census(result.stderr, ids, mode, execution)
                print(execution, mode, "join hits/misses/retired ops:", rows)

    # Recreate both variants at one path to eliminate output-path effects.
    image, generated, off_ids = generate("control", "0")
    off_driver = image.with_suffix(".c").rename(work / "off.c")
    off_native = generated.rename(work / "off-native")
    _, _, default_ids = generate("control")
    if off_ids != default_ids or image_source(off_driver) != image_source(image.with_suffix(".c")):
        raise ValueError("joined LEN off and unset produced different image C")
    off_sources = {p.relative_to(off_native): p.read_bytes() for p in off_native.rglob("*.c")}
    default_sources = {p.relative_to(generated): p.read_bytes() for p in generated.rglob("*.c")}
    if (off_sources != default_sources or (off_native / "native-executors.txt").read_bytes() !=
            (generated / "native-executors.txt").read_bytes()):
        raise ValueError("joined LEN off and unset produced different native C or manifests")
    link_and_check(off_driver, off_native, off_ids, "off")
    link_and_check(image, generated, default_ids, "default")
    link_and_check(*generate("no-pair-gate", "1", BENDER_WPO_PAIR_JOINS="0"), "pair-off")
    link_and_check(*generate("no-machine-gate", "1", BENDER_WPO_AOT_MACHINE="0"), "machine-off")

    edition = generate("enabled", "1")
    link_and_check(*edition, "on")
    link_and_check(*edition, "vm")
    link_and_check(*edition, "deopt", BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")
    print("AOT joined LEN: linked paths, VM fallback, signed zero and debugger parity passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-aot-join-length-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
