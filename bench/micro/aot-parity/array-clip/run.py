"""AI-authored differential for ordinary native AOT clipping. macOS/arm64."""

import argparse
import hashlib
import json
import os
import platform
import re
import shlex
import subprocess
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
MARKER = "/* AI-authored guarded array clipping strip. */"


def once(s, old, new):
    if s.count(old) != 1:
        raise ValueError(f"expected one {old!r} in generated source")
    return s.replace(old, new)


def run(out, timing):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "CLIP_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_SCHED_RUNNEXT="0", BENDER_NO_PROFILE="1")
    vm = ROOT / "build/bender"

    def cmd(args, *, stderr=None, **settings):
        return subprocess.run(args, cwd=ROOT, env={**env, **settings}, check=True, stdout=subprocess.PIPE,
                              stderr=stderr, timeout=180).stdout

    src = HERE / "fixture.ben"
    for arm in ("stock", "on"):
        args = [vm, "--aot", src, "--native", "--no-auto-pgo", "-c", "-o", out / arm]
        settings = {"BENDER_NATIVE_EXECUTORS": "1", "BENDER_NATIVE_ARRAY_CLIP": "0"} if arm == "stock" else {}
        (out / f"{arm}.emit").write_bytes(cmd(args, **settings))
    stock = (out / "stock-native/native.c").read_text()
    on = (out / "on-native/native.c").read_text()
    assert MARKER not in stock and on.count(MARKER) == 2
    first = re.search(r"static BenderNativeStep nx_\d+\(", stock)
    assert first and on.startswith(stock[:first.start()]), "shared native.c prelude changed"

    # All links use the same bytecode image and static runtime.
    img = out / "on.c"
    anchor = "      if (chunks_ok) {\n          /* mkimage appends"
    host = out / "proof-host.c"
    host.write_text(once(img.read_text(), anchor, """
      if (chunks_ok) {
          extern int clip_proof(BenderTable *); status = clip_proof(chunk_env); chunks_ok = 0;
      }
""" + anchor))
    oracle = out / "oracle-native.c"
    anchor = "static Bender cfun_executor_register("
    oracle.write_text(once(stock, anchor, "#define bender_native_registry_add(x) ((void)0)\n"
                           "#define bender_native_register(f,x) 0\n" + anchor))
    audit = out / "observed-native.c"
    audit.write_text("extern void clip_observe(int);\n" +
                     on.replace("double clip_lim =", "clip_observe(0); double clip_lim =")
                     .replace("    if (clip_store == 2)",
                              "    clip_observe(1); if (clip_store == 2) clip_observe(2);\n"
                              "    if (clip_store == 2)"))
    cc = shlex.split(os.environ.get("CC", "cc"))
    flags = ["-std=c99", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
             "-Ibuild", "-Isrc/include", "-Isrc/conf",
             "-iquote", "src/core", "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_TELEMETRY=0",
             "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NO_PGO", "-rdynamic"]
    links = [("vm", host, oracle), ("check", host, audit),
             ("stock-app", img, out / "stock-native/native.c"), ("on-app", img, out / "on-native/native.c")]
    if timing:
        links.extend((f"{arm}-default", img, out / f"{arm}-native/native.c") for arm in ("stock", "on"))
    for name, image, native in links:
        arm_flags = flags if not name.endswith("-default") else [
            flag for flag in flags if flag not in ("-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NO_PGO")]
        cmd([*cc, *arm_flags, image, native, *([HERE / "proof.c"] if image == host else []),
             ROOT / "build/libbender.a", "-lm", "-ldl", "-lpthread", "-o", out / name])
    with (out / "oracle.err").open("wb") as log:
        oracle_trace = cmd([out / "vm"], stderr=log)
    with (out / "observed.err").open("wb") as log:
        observed = cmd([out / "check"], stderr=log, CLIP_OBSERVE="1")
    for name, text in (("oracle", oracle_trace), ("observed", observed)):
        (out / f"{name}.trace").write_bytes(text)
    assert observed == oracle_trace, "compare oracle.trace and observed.trace"
    output = cmd([vm, src])
    assert output and cmd([out / "stock-app"]) == cmd([out / "on-app"]) == output
    hits = re.search(r"array-clip: (\d+) entries, (\d+) committed writes, (\d+) post-PUT GC exits",
                     (out / "observed.err").read_text())
    assert hits
    report = {"cases": observed.count(b"case "), "signals": observed.count(b"sig "),
              "native_observations": dict(zip(("entries", "writes", "post_put_gc_exits"), map(int, hits.groups()))),
              "trace_sha256": hashlib.sha256(observed).hexdigest(), "stdout": output.decode()}
    def measure(suffix):
        blocks = []
        for k in range(8):
            block = {}
            for arm in (("stock", "on") if k % 2 == 0 else ("on", "stock")):
                raw = list(map(int, cmd([out / f"{arm}-{suffix}"], CLIP_PHASE="time").splitlines()))
                assert len(raw) == 14
                block[arm] = raw
            blocks.append(block)
        return {"warm_ns": {a: median(median(b[a][2:]) for b in blocks) for a in ("on", "stock")},
                "paired_wins": sum(median(b["on"][2:]) < median(b["stock"][2:]) for b in blocks),
                "process_blocks": blocks}

    if timing:
        # No audit hooks in either pair. Array construction/reset is untimed.
        for suffix in ("app", "default"):
            assert cmd([out / f"stock-{suffix}"]) == cmd([out / f"on-{suffix}"]) == output
            report[suffix] = measure(suffix)
            print(suffix, report[suffix]["warm_ns"], "wins", report[suffix]["paired_wins"])
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print({k: v for k, v in report.items() if k not in ("app", "default")})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new build directory")
    parser.add_argument("--timing", action="store_true")
    args = parser.parse_args()
    if (platform.system(), platform.machine()) != ("Darwin", "arm64"):
        parser.exit(message="array-clip: skipped (target requires arm64 Apple Clang)\n")
    run(args.output.resolve(), args.timing)
