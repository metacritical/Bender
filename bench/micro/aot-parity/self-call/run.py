"""AI-authored untimed experiment for the two actual fib CALL_1 sites."""
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
SUITE = HERE.parents[1] / "upstream/bender/perf.ben"


def run(out):
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env["BENDER_NATIVE_EXECUTORS"] = "1"

    def invoke(cmd, *, capture=None, **extra):
        proc = subprocess.run(cmd, cwd=ROOT, env=dict(env, **extra), text=True,
                              stdout=subprocess.PIPE if capture else None, check=True, timeout=120)
        if capture:
            (out / capture).write_text(proc.stdout)
            print(proc.stdout, end="", flush=True)

    suite = SUITE.read_text()

    def fragment(start, end):
        a = suite.index(start)
        return suite[a:suite.index(end, a)]

    src = out / "defs.ben"
    src.write_text(fragment("(defn fib ", "# -----") + fragment("(defn qsort! ", "(defn sortperf"))
    census = out / "census.ben"
    census.write_text(src.read_text() + (HERE / "census.ben").read_text())
    invoke([ROOT / "build/bender", census], capture="census.txt", SELF_CALL_SORTED=str(out / "duplicates.sorted"))

    cc = shlex.split(os.environ.get("CC", "cc"))
    includes = ["-Isrc/include", "-Isrc/core", "-Isrc/conf"]
    common = [*cc, "-std=c99", "-O2", "-DBENDER_NATIVE_EXECUTORS", *includes]
    harness = [HERE / "prove.c", HERE / "fib-executor.c"]

    def link(output, runtime):
        invoke([*common, "-Wall", "-Wextra", "-Werror", *harness, runtime,
                "-lm", "-ldl", "-lpthread", "-o", output])

    stock = out / "stock"
    link(stock, ROOT / "build/libbender.a")
    invoke([stock, src, out / "fib", "--stock"], capture="stock.txt")

    # Alter only the disposable amalgamated runtime copy; use the real
    # registration and exact verifier, not a test that sets their result bits.
    switch = "        switch (n->words[i] & 0xFF) {\n"
    anchor = switch + "            case JOP_NOOP: case JOP_RETURN: case JOP_RETURN_NIL:"
    probe = """            case JOP_LOAD_SELF: {
                extern const BenderNativeCode fib_code;
                if (n != &fib_code || i != 0 || d->environments_length != 0) return 0;
                break;
            }
"""
    original = (ROOT / "build/c/bender.c").read_text()
    assert original.count(anchor) == 1
    amalg = out / "bender.c"
    amalg.write_text(original.replace(anchor, anchor.replace(switch, switch + probe)))
    obj = out / "bender.o"
    invoke([*common, "-c", amalg, "-o", obj])
    proof = out / "proof"
    link(proof, obj)
    invoke([proof, src, out / "fib"], capture="proof.txt")

    expected = json.loads((HERE.parent / "vector-check.json").read_text())["sha256"]
    for name in ("fib", "duplicates.sorted"):
        digest = hashlib.sha256((out / name).read_bytes()).hexdigest()
        assert digest == expected[name], (name, digest)
        print(f"{name} matches vector-check: {digest}", flush=True)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
