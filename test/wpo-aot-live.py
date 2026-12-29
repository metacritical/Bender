"""AI-authored linked Stage 1 AOT recovery regression.

Requires Clang and a native-executors build on a supported binary64 NaN-boxing
host. Run with `python3 -B test/wpo-aot-live.py`; WPO_MACHINE_BUILD and
BENDER_TOOLS may override the build and tools directories for qualification.
"""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-aot-machine.ben"


def check(work):
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(TOOLS), BENDER_WPO_AOT_MACHINE="1", BENDER_WPO_AOT_RECOVERY="1",
               BENDER_JIT="off", BENDER_NO_PROFILE="1", BENDER_TIMESLICE="0",
               XDG_CACHE_HOME=str(work / "cache"))

    def run(*argv):
        result = subprocess.run(argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError((argv, result.stdout.decode(), result.stderr.decode()))
        return result.stdout

    run(BUILD / "bender", "build", SOURCE, "--production", "--no-pgo", "--no-jit",
        "--no-incremental", "-o", work / "app")
    generated = work / "app-native"
    manifest = dict(line.split(" ", 1)[::-1] for line in
                    (generated / "native-executors.txt").read_text().splitlines())
    defines = []
    for name, prefix in (("exchange", "EXCHANGE"), ("divide-down", "DIVIDE")):
        ident = int(manifest[name])
        defines.extend((f"-D{prefix}_CODE=nx_{ident}_code", f"-D{prefix}_BODY=nx_machine_{ident}"))
    probe = work / "probe"
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))
    run("clang", "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off", "-UNDEBUG",
        "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
        "-iquote", ROOT / "src/core", "-I", generated, *defines,
        ROOT / "test/wpo-aot-live.c", BUILD / "libbender.a", *libs, "-o", probe)
    print(run(probe).decode().strip())


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="aot-live-", dir=ROOT.parent) as folder:
        check(Path(folder))
