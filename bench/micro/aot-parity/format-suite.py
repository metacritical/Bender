"""AI-authored AOT screen: same generated image, two runtime archives."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE.parent / "upstream/bender/perf.ben"


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def run(out, baseline):
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    env = {k: v for k,v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1")
    new = ROOT / "build/libbender.a"
    assert sha(new) != sha(baseline)
    source = out / "suite.ben"
    text = SOURCE.read_text()
    original = '(buffer/push-string buf (string/format "%d %d\\n" i (+ i 1)))'
    assert text.count(original) == 1
    source.write_text(text.replace(original, '(buffer/format buf "%d %d\\n" i (+ i 1))'))
    image = out / "suite"
    with (out / "emit.log").open("w") as f:
        start = time.monotonic()
        subprocess.run([ROOT / "build/bender", "--aot", source, "--native", "--no-auto-pgo",
                        "-c", "-o", image], cwd=ROOT, env=env, stdout=f,
                       stderr=subprocess.STDOUT, check=True, timeout=120)
        emit_s = time.monotonic()-start
    c = out/"suite.c"
    native = out/"suite-native/native.c"
    flags = ["-O3","-fwrapv","-fno-math-errno","-fno-trapping-math","-ffp-contract=off",
             "-DBENDER_AOT_NATIVE_INIT","-Ibuild","-Isrc/include"]
    builds = {}
    for arm, archive in (("old",baseline),("new",new)):
        exe = out / arm
        start = time.monotonic()
        subprocess.run(["/usr/bin/cc",*flags,c,native,archive,"-lm","-lpthread","-o",exe],
                       cwd=ROOT,env=env,check=True,timeout=120)
        builds[arm] = dict(link_s=time.monotonic()-start, executable_sha256=sha(exe), archive_sha256=sha(archive))
    runpy.run_path(str(HERE.parent / "aot/suite-screen.py"))["run"](out/"old",out/"new",out/"panel")
    raw = json.loads((out/"panel/results.json").read_text())
    result = {k:raw[k] for k in ("authorship","host","revision","settings","julia","blocks","summary")}
    validation = {arm:{k:v[k] for k in ("values","print_bytes","print_sha256","stderr")}
                  for arm,v in raw["validation"].items()}
    result.update(builds=builds, validation=validation, emit_s=emit_s, flags=flags,
                  native_c_sha256=sha(native), image_c_sha256=sha(c), bender_source_sha256=sha(source),
                  julia_source_sha256=sha(HERE.parent/"upstream/julia/perf.jl"))
    (out/"format-suite.json").write_text(json.dumps(result,indent=2)+"\n")


if __name__ == "__main__":
    run(*(Path(a).resolve() for a in sys.argv[1:]))
