"""AI-authored linked regression. Run with `make NATIVE_EXECUTORS=1 test-wpo-aot-machine`.

Requires Python 3, Clang, and the Stage 1 native-executors runtime on a
supported binary64 NaN-boxing host. With the runtime already at `build/`,
run directly with `python3 -B test/wpo-aot-machine-constants.py`.
"""
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "test/fixtures/wpo-aot-machine-constants.ben"
COMPILER = (ROOT / "build/bender").resolve()


def check(work):
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_WPO_AOT_MACHINE="1",
               BENDER_WPO_SITES="1", BENDER_JIT="off", BENDER_NO_PROFILE="1",
               BENDER_TIMESLICE="0", XDG_CACHE_HOME=str(work / "cache"))

    def run(*argv, **settings):
        return subprocess.run(argv, cwd=work, env={**env, **settings}, check=True,
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, timeout=180).stdout

    app = work / "app"
    report = work / "work.json"
    build_log = run(COMPILER, "build", SOURCE, "--production", "--no-pgo",
                    "--no-jit", "--no-incremental", "-o", app)
    assert b"wpo-machine-frame" in build_log, build_log
    oracle = run(COMPILER, "--no-jit", SOURCE)
    assert oracle == b"-0x0p+0\n0x0p+0\n-0x0p+0\n0x0p+0\n"
    for deopt in ("0", "1"):
        assert run(app, "--work-profile", report, BENDER_NATIVE_FORCE_DEOPT=deopt) == oracle
        data = json.loads(report.with_suffix(".json.sites.json").read_text())
        assert data["dropped"] == data["truncated"] == 0
        sites = [(row["name"], row["pc"], row["machine_hits"], row["machine_misses"])
                 for row in data["sites"] if row["machine_hits"] or row["machine_misses"]]
        assert sites == [("constant-loop", 0, 4, 0) if deopt == "0"
                         else ("constant-loop", 0, 0, 4)], sites

    generated = work / "app-native"
    manifest = dict(line.split(" ", 1)[::-1] for line in
                    (generated / "native-executors.txt").read_text().splitlines())
    ident = int(manifest["constant-loop"])
    build = COMPILER.parent
    probe = work / "probe"
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))
    run("clang", "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off",
        "-UNDEBUG", "-I", build, "-I", ROOT / "src/include",
        "-I", ROOT / "src/conf", "-iquote", ROOT / "src/core", "-I", generated,
        f"-DCODE=nx_{ident}_code", f"-DBODY=nx_machine_{ident}",
        ROOT / "test/wpo-aot-machine-constants.c", build / "libbender.a", *libs, "-o", probe)
    print(run(probe).decode().strip())


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="aot-machine-constants-", dir=ROOT.parent) as folder:
        check(Path(folder))
