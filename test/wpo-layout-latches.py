"""AI-authored linked differential for both production loop-array frame modes.

Run `python3 -B test/wpo-layout-latches.py` from a checkout built with native
executors on a POSIX host with a C compiler. The parked-frame checks require
interpreter interrupts. An optional directory argument retains the artifacts.
The nested loops, including cold-exit probes, require both loop-array switches.
WPO_MACHINE_BUILD, BENDER_BIN, CC and WPO_LOOP_ARRAY_CLIBS can override the
build directory, CLI, compiler and probe link libraries respectively.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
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
    main.write_text("(import ./latch-cases :as fixture)\n"
                    "(tuple fixture/single fixture/multiple fixture/nested fixture/nested-cold)\n")
    bender = os.environ.get("BENDER_BIN", BUILD / "bender")
    compiler = shlex.split(os.environ.get("CC", "cc"))
    libs = shlex.split(os.environ.get("WPO_LOOP_ARRAY_CLIBS", "-lm -ldl -lpthread"))

    def build(mode, expected, **settings):
        lane = work / mode
        lane.mkdir()
        output = run(bender, "build", main, "--production", "--no-pgo", "--no-incremental",
                     "--no-jit", "-o", lane / "image", **settings)
        selected = re.findall(r"^native-executor (\d+) wpo-layout-latches-(\S+) loop-array$",
                              output, re.M)
        ids = {name: ident for ident, name in selected}
        if len(selected) != len(expected) or set(ids) != expected:
            raise RuntimeError(f"Expected loop-array fixtures {sorted(expected)} in {mode}:\n{output}")
        return lane, ids

    def linked_probe(lane, ids, local_frame, view):
        source = (lane / "image-native/native.c").read_text()
        assert source.count("/* WPO loop array local frame */") == len(ids) * int(local_frame)
        latches = 3 + 2 * len(ids.keys() & {"nested", "nested-cold"})
        assert source.count("bender_native_view_poll(&loop_view)") == latches * int(view)

        probe = lane / "probe"
        macros = [f"-D{name.upper().replace('-', '_')}_{member.upper()}=nx_{ident}_{member}"
                  for name, ident in ids.items() for member in ("code", "entries", "edges", "fallbacks")]
        run(*compiler, "-std=c99", "-O2", "-ffp-contract=off", "-fno-fast-math", "-UNDEBUG",
            "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
            "-iquote", ROOT / "src/core", "-I", lane / "image-native", "-DBENDER_NATIVE_TELEMETRY=1",
            *macros, "-DTEST_POLL_VIEW=" + view, ROOT / "test/wpo-layout-latches.c",
            BUILD / "libbender.a", *libs, "-o", probe)
        output = run(probe, BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
        if view == "1":
            rejected = run(probe, "reject", BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
            assert rejected == output
        return output

    single_header = {"single", "multiple"}
    lane, ids = build("multi-header-unset", single_header)
    results = [linked_probe(lane, ids, "0", "0")]
    build("multi-header-disabled", single_header, BENDER_WPO_LOOP_MULTI_HEADER="0")
    build("loop-array-disabled", set(), BENDER_WPO_LOOP_ARRAY="0", BENDER_WPO_LOOP_MULTI_HEADER="1")

    for mode, local_frame, view in (("write-through", "0", "0"), ("local-frame", "1", "0"),
                                    ("view", "0", "1"), ("local-view", "1", "1")):
        lane, ids = build(mode, single_header | {"nested", "nested-cold"}, BENDER_WPO_LOOP_MULTI_HEADER="1",
                          BENDER_WPO_LOOP_LOCAL_FRAME=local_frame, BENDER_WPO_LOOP_POLL_VIEW=view)
        results.append(linked_probe(lane, ids, local_frame, view))
    assert len(set(results)) == 1
    print(results[0], end="")


if __name__ == "__main__":
    if len(sys.argv) == 2:
        work = Path(sys.argv[1]).resolve()
        work.mkdir()
        check(work)
    else:
        with tempfile.TemporaryDirectory(prefix="loop-latches-", dir=ROOT.parent) as folder:
            check(Path(folder))
