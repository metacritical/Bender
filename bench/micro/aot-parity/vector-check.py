"""AI-authored untimed VM/native-AOT/Julia whole-output gate for future scalar work."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SUITE = HERE.parent / "upstream"


def fragment(suite, start, end):
    a = suite.index(start)
    return suite[a:suite.index(end, a)]


def source(suite):
    return (fragment(suite, "(defn fib ", "# -----") +
            fragment(suite, "(defn mandel ", "(defn mandelperf") +
            fragment(suite, "(defn qsort! ", "(defn sortperf") +
            (HERE / "vector-check.ben").read_text())


def verify(out):
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    src = out / "vector-check.ben"
    src.write_text(source((SUITE / "bender/perf.ben").read_text()))
    vm = ROOT / "build/bender"
    image = out / "vector-check"
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "JULIA_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_TOOLS=str(ROOT / "tools"))
    def invoke(cmd, **opts):
        subprocess.run(cmd, cwd=ROOT, env=dict(env, **opts), check=True, timeout=120)
    invoke([vm, "--aot", src, "--native", "--no-auto-pgo", "-o", image])
    for mode, cmd in (("vm", [vm, src]), ("aot", [image])):
        dest = out / mode
        dest.mkdir()
        invoke(cmd, AOT_VECTOR_OUT=str(dest))
    hashes = {}
    names = ("mandel", "fib", "uniform.input", "uniform.sorted", "duplicates.input", "duplicates.sorted")
    for name in names:
        raw = (out / "aot" / name).read_bytes()
        assert raw == (out / "vm" / name).read_bytes(), name
        hashes[name] = hashlib.sha256(raw).hexdigest()
    a, b = 0, 1
    for n, (v,) in enumerate(struct.iter_unpack("<d", (out / "aot/fib").read_bytes())):
        assert v == a, (n, v, a)
        a, b = b, a + b
    assert (out / "aot/fib").stat().st_size == 21*8
    invoke(["julia", "--startup-file=no", "-t1", HERE / "vector-check.jl",
            SUITE / "julia/perf.jl", out / "aot"])
    receipt = dict(authorship="AI-authored untimed whole-output check", mandel_points=546,
                   fib_inputs=21, sorted_lengths=[5000, 5000], sha256=hashes,
                   generated_source_sha256=hashlib.sha256(src.read_bytes()).hexdigest())
    (out / "vector-check.json").write_text(json.dumps(receipt, indent=2)+"\n")
    print("VM, native AOT and independent oracles agree:", receipt)


if __name__ == "__main__":
    verify(Path(sys.argv[1]).resolve())
