"""Compare linked ARM64 object bodies and in-process loop times on Apple Silicon.

Run from a clean native build with --out NEW_DIRECTORY. Keep the directory
private: it includes binaries, raw samples, and source paths.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
import json
import os
from pathlib import Path
import platform
import re
from statistics import median
import subprocess

from wpo_aot_loops import BENDER, KERNELS, ROOT, SOURCE, digest, orders, parse, recovery_plans


def measure(out, baseline):
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires native Apple Silicon, Apple Clang, LLDB and SBCL")
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("BENDER_", "JANET_", "WPO_", "DYLD_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"), LC_ALL="C",
               CC="/usr/bin/clang", XDG_CACHE_HOME=str(out / "cache"))

    def run(label, args, **options):
        result = subprocess.run(args, env={**env, **options}, cwd=out, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=180)
        (out / (label + ".stdout")).write_bytes(result.stdout)
        (out / (label + ".stderr")).write_bytes(result.stderr)
        result.check_returncode()
        return result.stdout

    args = ["32768", "512"]
    src = SOURCE / "loops.ben"
    peer = SOURCE / "loops.lisp"
    oracle = parse(run("oracle", [BENDER, "--no-jit", src, *args]))
    # Include the first refused poll and tiny inputs on both sides of the
    # strict comparison. Never include these replays in timed samples.
    boundaries = {n: parse(run("vm-boundary-" + n, [BENDER, "--no-jit", src, n, "1"]))
                  for n in ("0", "-0.0", "5e-324", "0.5", "65536", "65537")}
    native_src = SOURCE / "loops.c"
    report = dict(host=platform.platform(), version=run("version", [BENDER, "-v"]).decode().strip(),
                  revision=run("revision", ["git", "-C", ROOT, "rev-parse", "HEAD"]).decode().strip(),
                  inputs=args, oracle=oracle, sources={p.name: digest(p) for p in (src, peer, native_src)},
                  compiler=digest(BENDER), builds={}, blocks=[], entries={}, boundaries=boundaries)
    if report["revision"][:9] not in report["version"]:
        raise RuntimeError("rebuild build/bender at the measured revision")
    prior = dict(BENDER_WPO_MACHINE_ARM64_FAST="1", BENDER_WPO_MACHINE_NAN_CHAIN="1")
    math = dict(BENDER_WPO_MACHINE_EDGE_FACTS="1", BENDER_WPO_MACHINE_RANGES="1",
                BENDER_WPO_MACHINE_RECOVERY_COPIES="1")
    arms = {"c": {}, "direct": {}, "prior": prior,
            **{k.removeprefix("BENDER_WPO_MACHINE_").lower(): {k: v} for k, v in math.items()},
            "math": math, "combined": {**prior, **math},
            "double": {**math, "BENDER_WPO_MACHINE_DOUBLE": "1"},
            "compact-double": {**prior, **math, "BENDER_WPO_MACHINE_DOUBLE": "1"}}
    commands = {}
    for name, opts in arms.items():
        flags = ["--production", "--backend", "c" if name == "c" else "direct",
                 "--no-pgo", "--no-jit", "--no-incremental"]
        exe = out / name
        raw = run(name + "-build", [BENDER, "build", src, *flags, "-o", exe], **opts)
        log = raw.decode() + (out / (name + "-build.stderr")).read_text()
        meta = report["builds"][name] = dict(flags=flags, options=opts, exe_sha=digest(exe))
        commands[name] = [exe, *args, "time"]
        parse(run(name + "-fallback", [exe, *args], BENDER_NATIVE_FORCE_DEOPT="1",
                  BENDER_NATIVE_NO_CONTINUATION="1"), oracle)
        if name == "c":
            continue
        for n, checksums in boundaries.items():
            parse(run(name + "-boundary-" + n, [exe, n, "1"]), checksums)
        native = out / (name + "-native")
        assert "direct AOT: 3 ARM64 object bodies" in log
        meta["object"] = digest(native / "native-arm64.o")
        ids = dict(zip(KERNELS, ("1", "2", "3")))
        meta["recovery"] = recovery_plans(log, (native / "native.c").read_text(), ids, name)
        meta["body_bytes"] = {}
        for kernel, ident in ids.items():
            sym = f"_nx_arm64_{ident}_body"
            text = run(name + "-" + kernel, ["objdump", "-d", "--disassemble-symbols=" + sym, exe]).decode()
            obj = run(name + "-" + kernel + "-obj", ["objdump", "-d", "--disassemble-symbols=" + sym,
                                                      native / "native-arm64.o"]).decode()
            pattern = r"^[ \t]*([0-9a-f]+):\s+([0-9a-f]{8})\s+(.+)$"
            listing = re.findall(pattern, text, re.M)
            assert [row[1] for row in listing] == [row[1] for row in re.findall(pattern, obj, re.M)]
            assert listing[-1][2].strip() == "ret" and f"<{sym}>:" in text
            if "BENDER_WPO_MACHINE_EDGE_FACTS" in opts:
                assert not re.search(r"\bcset\b", text), (name, kernel, "boxed comparison")
            meta["body_bytes"][kernel] = len(listing) * 4
    if baseline:
        old = json.loads((baseline / "results.json").read_text())
        assert all(old["sources"][p.name] == digest(p) for p in (src, peer))
        assert old["inputs"] == args and old["oracle"] == oracle
        assert old["builds"]["direct"]["exe_sha"] == digest(baseline / "direct")
        report["baseline"] = dict(version=old["version"], exe_sha=digest(baseline / "direct"),
                                  same_object=old["builds"]["direct"]["object"] == report["builds"]["direct"]["object"])
        commands["baseline"] = [baseline / "direct", *args, "time"]
    commands["vm"] = [BENDER, "--no-jit", src, *args, "time"]
    run("clang-build", [env["CC"], "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off",
                        native_src, "-o", out / "clang"])
    commands["clang"] = [out / "clang", *args]
    report["clang"] = run("clang-version", [env["CC"], "--version"]).decode()
    report["sbcl"] = run("sbcl-version", ["sbcl", "--version"]).decode()
    sb = ["sbcl", "--noinform", "--no-sysinit", "--no-userinit"]
    fasl = out / "peer.fasl"
    run("sbcl-build", [*sb, "--non-interactive", "--eval",
                       f'(compile-file {json.dumps(str(peer))} :output-file {json.dumps(str(fasl))})'])
    commands["sbcl"] = [*sb, "--script", fasl, *args]
    run("sbcl-asm", [*sb, "--non-interactive", "--load", fasl, "--eval",
                     "(mapc #'disassemble '(reduction midpoint swap))", "--end-toplevel-options", "64", "1"])
    for name, cmd in commands.items():
        parse(run(name + "-warm", cmd), oracle, timed=True)
    for i, order in enumerate(orders(list(commands))):
        # For even counts the two central indices in the generator coincide.
        order = list(dict.fromkeys(order))
        assert len(order) == len(commands)
        values = {n: parse(run(f"{i}-{n}", commands[n]), oracle, timed=True) for n in order}
        report["blocks"].append(dict(order=order, ms=values, load=os.getloadavg()[0]))
    report["medians"] = {n: {k: median(row["ms"][n][k] for row in report["blocks"])
                             for k in KERNELS} for n in commands}
    for name in arms:
        if name == "c":
            continue
        for i, kernel in enumerate(KERNELS, 1):
            sym = f"nx_arm64_{i}_body"
            cmd = ["lldb", "--batch", "--no-lldbinit",
                   "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
                   "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false",
                   "-o", "breakpoint set -n " + sym, "-o",
                   "process launch -o /dev/null -i /dev/null -- " + " ".join([*args, "time"]),
                   "-o", "breakpoint list 1", out / name]
            text = run(name + "-" + kernel + "-entry", cmd).decode()
            assert "stop reason = breakpoint 1.1" in text
            assert f"name = '{sym}', locations = 1, resolved = 1, hit count = 1" in text
            report["entries"].setdefault(name, []).append(kernel)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["medians"])
    print({n: m.get("body_bytes") for n, m in report["builds"].items()})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--baseline", type=Path, help="earlier run directory with its direct executable")
    args = parser.parse_args()
    measure(args.out.resolve(), args.baseline.resolve() if args.baseline else None)
