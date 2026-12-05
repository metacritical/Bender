"""AI-authored VM/native state comparison; instrumentation is never timed."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
PERF = HERE.parents[1] / "upstream/bender/perf.ben"


def replace(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


def run(out, sanitize):
    out.mkdir(parents=True, exist_ok=False)
    vm = ROOT / "build/bender"
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "FILL_PROOF_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_FILL_PRIMITIVES="1", BENDER_NO_PROFILE="1", BENDER_JIT="off",
               XDG_CACHE_HOME=str(out / "cache"), ASAN_OPTIONS="detect_leaks=0")

    def cmd(args, name, **settings):
        with (out / f"{name}.err").open("wb") as log:
            return subprocess.run(args, cwd=ROOT, env=env | settings, check=True,
                                  stdout=subprocess.PIPE, stderr=log, timeout=180).stdout

    source = PERF.read_text()
    prog = out / "fill.ben"
    prog.write_text(source[source.index("(defn buffer-rand!"):source.index("(defn randmatmul")] +
                    '(setdyn :fill-proof-target buffer-rand!)\n(defn main [&] nil)\n')
    cmd([vm, "--aot", prog, "--native", "--no-auto-pgo", "-c", "-o", out / "app"], "emit")
    image = out / "host.c"
    begin = "      if (chunks_ok) {\n          /* mkimage appends"
    image.write_text(replace((out / "app.c").read_text(), begin,
                     "      if (chunks_ok) { extern int fill_proof(BenderTable *);"
                     " status = fill_proof(chunk_env); chunks_ok = 0; }\n" + begin))
    body = (out / "app-native/native.c").read_text()
    anchor = "static Bender cfun_executor_register("
    oracle = replace(body, anchor, "#define bender_native_registry_add(x) ((void)0)\n"
                         "#define bender_native_register(f,x) 0\n" + anchor)
    observed = "extern void fill_observe(int, int);\n" + body
    for n, name in enumerate(("rng_draw", "f64_append")):
        lines = [s for s in observed.splitlines() if f"nxhit_ = bender_native_{name}(" in s]
        assert len(lines) == 1
        observed = replace(observed, lines[0], lines[0] + f"\n  fill_observe({n}, nxhit_);")
    flags = ["-std=c99", "-O2", "-fwrapv", "-ffp-contract=off", "-Ibuild", "-Isrc/include",
             "-Isrc/conf", "-iquote", "src/core", "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NO_PGO",
             "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_AOT_NATIVE_INIT"]
    runtime = ROOT / "build/libbender.a"
    if sanitize:
        flags += ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                  "-DBENDER_STATIC_ABI", "-DBENDER_NO_DYNAMIC_MODULES"]
        runtime = out / "runtime.o"
        cmd(["cc", *flags, "-c", "build/c/bender.c", "-o", runtime], "runtime")
    traces = {}
    for name, text in (("vm", oracle), ("native", observed)):
        native = out / f"{name}.c"
        native.write_text(text)
        exe = out / name
        cmd(["cc", *flags, image, native, HERE / "proof.c", runtime, "-o", exe], name + "-link")
        traces[name] = cmd([exe], name, **({"FILL_PROOF_NATIVE": "1"} if name == "native" else {}))
        (out / f"{name}.trace").write_bytes(traces[name])
    assert traces["vm"] == traces["native"], "diff vm.trace native.trace"
    trace = traces["vm"]
    report = {"cases": trace.count(b"case "), "parks": trace.count(b"\npark "),
              "sha256": hashlib.sha256(trace).hexdigest(), "sanitized": sanitize,
              "observations": [line for line in (out / "native.err").read_text().splitlines()
                               if line.startswith(("draw:", "append:"))]}
    (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("--sanitize", action="store_true")
    args = p.parse_args()
    run(args.out.resolve(), args.sanitize)
