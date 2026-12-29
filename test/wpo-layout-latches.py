"""AI-authored linked differential for production loop-array latch handling.

Run `python3 -B test/wpo-layout-latches.py` from a checkout built with native
executors and interpreter interrupts on a POSIX host with a C compiler.
WPO_MACHINE_BUILD, CC and WPO_LOOP_ARRAY_CLIBS can override the build
directory, compiler and probe link libraries respectively.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()


def check(work):
    # The production build resolves its source and runtime library relative to
    # BENDER_TOOLS, even if the executable came from another checkout.
    for name, target in (("tools", ROOT / "tools"), ("src", ROOT / "src"), ("build", BUILD)):
        (work / name).symlink_to(target, target_is_directory=True)
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(LC_ALL="C", BENDER_TOOLS=str(work / "tools"), BENDER_NATIVE_EXECUTORS="1",
               BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_QUANTUM_REFILL="0",
               BENDER_SCHED_FAIRTICK="0", BENDER_WPO_PGO="0", BENDER_WPO_SCALAR="0",
               BENDER_WPO_LOOP_ARRAY="1", BENDER_WPO_SITES="1",
               XDG_CACHE_HOME=str(work / "cache"))

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=ROOT, stdin=subprocess.DEVNULL, capture_output=True,
                                text=True, timeout=180, env={**env, **settings})
        if result.returncode:
            raise RuntimeError(f"{shlex.join(map(str, argv))}\n{result.stdout}{result.stderr}")
        return result.stdout

    # The callgraph discovers assembled definitions through the real import
    # channel, where the module has already evaluated its asm forms.
    (work / "latch-cases.ben").symlink_to(ROOT / "test/wpo-layout-latches.ben")
    main = work / "main.ben"
    main.write_text("(import ./latch-cases :as fixture)\n(tuple fixture/single fixture/multiple)\n")
    output = run(BUILD / "bender", "build", main,
                 "--production", "--no-pgo", "--no-incremental", "--no-jit", "-o", work / "image")
    selected = re.findall(r"^native-executor (\d+) wpo-layout-latches-(\S+) loop-array$",
                          output, re.M)
    ids = {name: ident for ident, name in selected}
    if len(selected) != 2 or set(ids) != {"single", "multiple"}:
        raise RuntimeError(f"Expected both fixtures to be admitted as loop-array executors:\n{output}")

    compiler = shlex.split(os.environ.get("CC", "cc"))
    libs = shlex.split(os.environ.get("WPO_LOOP_ARRAY_CLIBS", "-lm -ldl -lpthread"))
    probe = work / "probe"
    macros = [f"-D{name.upper()}_{member.upper()}=nx_{ident}_{member}"
              for name, ident in ids.items() for member in ("code", "entries", "edges", "fallbacks")]
    run(*compiler, "-std=c99", "-O2", "-ffp-contract=off", "-fno-fast-math", "-UNDEBUG",
        "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
        "-iquote", ROOT / "src/core", "-I", work / "image-native", "-DBENDER_NATIVE_TELEMETRY=1",
        *macros, ROOT / "test/wpo-layout-latches.c", BUILD / "libbender.a", *libs, "-o", probe)
    print(run(probe, BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1"), end="")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="loop-latches-", dir=ROOT.parent) as folder:
        check(Path(folder))
