"""Check scalar recursive calls, recovery and linked code on macOS ARM64.

AI-authored by OpenAI GPT-6.2 Astra. Uses the panel's unmodified timed
sources; diagnostics and forced fallback are separate from timed launches.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess

import run as panel


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def qualify(out):
    require(platform.system() == "Darwin" and platform.machine() == "arm64",
            "this disassembly check requires macOS ARM64")
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(CC="clang", BENDER_NO_PROFILE="1", BENDER_PATH=str(panel.ROOT / "lib"),
               BENDER_TOOLS=str(panel.ROOT / "tools"), XDG_CACHE_HOME=str(out / "cache"))

    def run(args, **settings):
        p = subprocess.run(args, cwd=out, env={**env, **settings}, capture_output=True,
                           text=True, timeout=300)
        require(not p.returncode and "registration refused" not in p.stderr,
                f"{args[0]}: {p.stdout[-800:]} {p.stderr[-1800:]}")
        return p.stdout

    def build(label, source, fp=False):
        exe = out / label
        text = run([panel.BENDER, "build", source, "--production", "--no-jit", "--no-pgo",
                    "--no-incremental", "-o", exe], BENDER_NATIVE_RECURSIVE_FP_COUNT=str(int(fp)))
        (out / f"{label}.log").write_text(text)
        match = re.search(r"^recursive-native (\d+) tak$", text, re.M)
        require(match, f"{label}: Tak not selected for native recursion")
        return exe, f"nr{match[1]}"

    def native_source(label):
        return (out / f"{label}-native/native.c").read_text()

    def words(label, tag):
        pattern = rf"static const uint32_t {tag}_words\[\] = \{{([^}}]+)\}};"
        found, = re.findall(pattern, native_source(label))
        return found

    args = [str(i) for pair in panel.CASES.values() for i in pair]
    checksums = {}
    for name, (n, calls) in panel.CASES.items():
        values = [panel.reference(name, n, i) for i in range(calls)]
        checksums[name] = (values[0], sum(values))

    ports = panel.HERE
    commands = {}
    timed_words = {}
    other_code = {}
    for label in ("base", "fp"):
        exe, tag = build(label, ports / "panel.ben", label == "fp")
        symbol = tag + "_level"
        timed_words[label] = words(label, tag)
        c = native_source(label)
        before, _, body = c.partition("static NrgRet " + symbol + "(")
        _, end, after = body.partition(f"static BenderNativeStep {tag}(")
        require(end, f"{label}: missing recursive entry")
        other_code[label] = before + after
        commands[label] = [exe, *args]
        asm = run(["/usr/bin/objdump", "-d", "--no-show-raw-insn",
                   "--disassemble-symbols=_" + symbol, exe])
        (out / f"{label}.asm").write_text(asm)
        require(len(re.findall(rf"\bbl\s+\S+ <_{symbol}>", asm)) == 3,
                f"{label}: check three recursive edges")
        for op in ("fcvtzs", "scvtf"):
            require((re.search(rf"\b{op}\b", asm) is not None) == (label == "base"),
                    f"{label}: unexpected {op} in {symbol}")
        trace = run(["lldb", "--batch", "-o", "breakpoint set -n " + symbol,
                     "-o", "run " + " ".join(args), "-o", "thread backtrace -c 5", exe])
        (out / f"{label}.stack").write_text(trace)
        require("stop reason = breakpoint" in trace and f"`{symbol}" in trace,
                f"{label}: missing execution witness")
    require(other_code["base"] == other_code["fp"], "generated code outside Tak changed")

    # Compile both full panel files. Disassemble the loaded timed FASL,
    # with its argv set before loading (its top-level forms run the panel).
    for label in ("default", "declared"):
        fasl = out / (label + ".fasl")
        cmd = [*panel.SBCL, "--non-interactive"]
        if label == "declared":
            cmd.extend(["--eval", "(push :panel-declared *features*)"])
        run([*cmd, "--eval", f"(compile-file {json.dumps(str(ports / 'panel.lisp'))} "
             f":output-file {json.dumps(str(fasl))})"])
        argv = " ".join(json.dumps(x) for x in ["panel", *args])
        text = run([*panel.SBCL, "--non-interactive", "--eval", f"(setf sb-ext:*posix-argv* '({argv}))",
                    "--load", fasl, "--eval", "(disassemble #'tak)"])
        require("; disassembly for TAK" in text, f"{label}: no SBCL disassembly")
        if label == "declared":
            require(len(re.findall(r"\bBL L\d+\b", text)) == 3, "check SBCL recursive edges")
        (out / f"{label}.asm").write_text(text)
        commands[label] = [*panel.SBCL, "--script", fasl, *args]

    fixture = panel.ROOT / "test/fixtures/recursive-count-recovery.ben"
    oracle = run([panel.BENDER, "--no-jit", fixture])
    for label in ("base", "fp"):
        recovery = "recovery-" + label
        exe, tag = build(recovery, fixture, label == "fp")
        require(words(recovery, tag) == timed_words[label], "recovery bytecode differs from timed Tak")
        for forced in ("0", "1"):
            require(run([exe], BENDER_NATIVE_FORCE_DEOPT=forced) == oracle,
                    f"{label}: recovery mismatch (force={forced})")
    (out / "recovery.txt").write_text(oracle)

    arms = list(commands)
    # Four-arm Williams design; each arm occupies each position twice,
    # each ordered pair is adjacent twice. A separate warm-up precedes it.
    blocks = []
    for name in arms:
        panel.parse(run(commands[name]), checksums)
    for block in range(8):
        order = [arms[(i + block) % 4] for i in (0, 1, 3, 2)]
        load = os.getloadavg()[0]
        times = {name: panel.parse(run(commands[name]), checksums) for name in order}
        blocks.append(dict(order=order, load_before=load, load_after=os.getloadavg()[0], ms=times))
    medians = {arm: statistics.median(b["ms"][arm]["tak"] for b in blocks) for arm in arms}
    files = [out / s for s in ("base", "fp", "declared.fasl", "default.fasl")]
    files += [ports / n for n in ("panel.ben", "panel.lisp")]
    files += [panel.BENDER, panel.ROOT / "tools/native-recursive-emit.ben", fixture, Path(__file__)]
    report = dict(bender=run([panel.BENDER, "-v"]).strip(), sbcl=run(["sbcl", "--version"]).strip(),
                  cc=run(["clang", "--version"]).splitlines()[0], host=platform.platform(),
                  sha256={p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in files},
                  cases=panel.CASES, checksums=checksums, blocks=blocks, tak_median_ms=medians)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["bender"], report["sbcl"], medians)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="new evidence directory")
    qualify(parser.parse_args().out.resolve())
