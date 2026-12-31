"""Trace the matched kernels and compare five independent opt-in lowerings.

Apple ARM64 qualification; compilation, disassembly, VM replay and site
instrumentation are outside all timed blocks. AI-authored by OpenAI GPT-6.2 Astra.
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


SWITCH = {
    "base": None,
    "capture": "BENDER_NATIVE_CAPTURED_ADD",
    "nil": "BENDER_NATIVE_RECURSIVE_NIL_RETURN",
    "tuple": "BENDER_NATIVE_TUPLE_READ",
    "key": "BENDER_NATIVE_NUMBER_KEY_GET",
    "pair": "BENDER_NATIVE_FILL_PAIR",
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def qualify(out):
    require(platform.system() == "Darwin" and platform.machine() == "arm64", "requires macOS ARM64")
    out.mkdir(parents=True)
    ports = panel.HERE
    source = ports / "panel.ben"
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(CC="clang", BENDER_NO_PROFILE="1", BENDER_NATIVE_RECURSIVE_FP_COUNT="1",
               BENDER_PATH=str(panel.ROOT / "lib"), BENDER_TOOLS=str(panel.ROOT / "tools"),
               XDG_CACHE_HOME=str(out / "cache"))
    args = [str(x) for pair in panel.CASES.values() for x in pair]
    checksums = {}
    for name, (n, calls) in panel.CASES.items():
        values = [panel.reference(name, n, i) for i in range(calls)]
        checksums[name] = values[0], sum(values)

    def run(label, cmd, **flags):
        p = subprocess.run(cmd, cwd=out, env={**env, **flags}, capture_output=True,
                           text=True, timeout=300)
        (out / f"{label}.stdout").write_text(p.stdout)
        (out / f"{label}.stderr").write_text(p.stderr)
        with (out / "commands.jsonl").open("a") as log:
            print(json.dumps(dict(label=label, cmd=list(map(str, cmd)), flags=flags, rc=p.returncode)), file=log)
        require(not p.returncode and "registration refused" not in p.stderr,
                f"{label}: exit {p.returncode}: {p.stderr[-1400:]}")
        return p.stdout

    def build(label, src, **flags):
        exe = out / label
        run("build-" + label, [panel.BENDER, "build", src, "--production", "--no-jit", "--no-pgo",
                               "--no-incremental", "-o", exe], **flags)
        return exe

    def c_source(label):
        return (out / (label + "-native") / "native.c").read_text()

    def words(label):
        # The nil-return arm changes descriptor tier and symbol, not the VM code.
        return set(re.findall(r"static const uint32_t (?:nx_|nr)\d+_words\[\] = \{([^}]+)\}", c_source(label)))

    source_defs, sep, _ = source.read_text().partition("(def args (dyn :args))")
    require(sep, "cannot separate the panel's definitions from its benchmark harness")
    fixture = panel.ROOT / "test/fixtures/panel-lowering-recovery.ben"
    recovery = out / "recovery.ben"
    recovery.write_text(source_defs + fixture.read_text())
    disasm = out / "bytecode.ben"
    functions = "fib tak tree count-nodes hash-lookup (adder 3) closures symbols qsort! weighted-sum sorting matrix"
    disasm.write_text(source_defs + f"(each f [{functions}] (def d (disasm f)) "
                      '(printf "%q %q %q" (d :name) (d :bytecode) (d :bytecode-words)))\n')
    run("bytecode", [panel.BENDER, "--no-jit", disasm])
    oracle = run("vm-recovery", [panel.BENDER, "--no-jit", recovery])
    require("recovery passed" in oracle, "incomplete VM replay")
    require("parked invoke @[7]" in oracle and "parked qsort! @[28 37]" in oracle,
            "the VM did not expose the captured call and the live recursive parent")
    panel.parse(run("vm-panel", [panel.BENDER, "--no-jit", source, *args]), checksums)
    commands = {}
    for label, switch in SWITCH.items():
        flags = {switch: "1"} if switch else {}
        exe = build(label, source, **flags)
        commands[label] = [exe, *args]
        require(words(label) == words("base"), label + ": timed bytecode changed")
        rec = build("rec-" + label, recovery, **flags)
        if label == "nil":
            pattern = r"static const uint32_t nr\d+_words\[\] = \{([^}]+)\}"
            qsort, = set(re.findall(pattern, c_source("nil"))) - set(re.findall(pattern, c_source("base")))
            require(qsort in re.findall(pattern, c_source("rec-nil")), "replay uses different sort bytecode")
        for mode in ("0", "1"):
            output = run("replay-" + label + "-" + mode, [rec], BENDER_NATIVE_FORCE_DEOPT=mode)
            require(output == oracle, label + ": recovery mismatch, force=" + mode)

    # The nil-return experiment must not displace the existing sort executor
    # when the target runtime cannot use its recursive replacement.
    for enabled in ("0", "1"):
        label = "tier-off-" + enabled
        run(label, [panel.BENDER, "--aot", source, "--native", "--no-jit", "--no-auto-pgo",
                    "-c", "-o", out / label], BENDER_NATIVE_EXECUTORS="0",
            BENDER_NATIVE_RECURSIVE_NIL_RETURN=enabled)
    require(c_source("tier-off-0") == c_source("tier-off-1"),
            "nil-return changed the generated C with native executors disabled")

    probe = build("sites", source, BENDER_WPO_SITES="1")
    profile = out / "work.json"
    panel.parse(run("sites", [probe, "--work-profile", profile, *args], BENDER_WPO_SITES="1"), checksums)
    sites = json.loads(Path(str(profile) + ".sites.json").read_text())
    require(not sites["dropped"] and not sites["truncated"], "incomplete PC census")
    call, = [s for s in sites["sites"] if s["name"] == "closures" and s["pc"] == 21]
    n, calls = panel.CASES["closures"]
    require(call["dispatches"] == call["exits"] == (1 + calls) * 32 * n, "closure exit census changed")

    def witness(arm, symbol, op=None):
        exe = out / arm
        tag = arm + "-" + symbol
        asm = run("asm-" + tag, ["/usr/bin/objdump", "-d", "--no-show-raw-insn",
                                "--disassemble-symbols=_" + symbol, exe])
        require("<_" + symbol + ">:" in asm, tag + ": symbol missing")
        # Deliver the VM's stack-growth faults to its handler; LLDB's
        # default Mach exception stop occurs before the later kernels run.
        cmd = ["lldb", "--batch", "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
               "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false",
               "-o", "breakpoint set -n " + symbol, "-o", "run " + " ".join(args)]
        if op:
            addresses = re.findall(r"^([0-9a-f]+):\s+" + op, asm, re.M)
            require(addresses, tag + ": operation not found")
            cmd.extend(["-o", "breakpoint disable 1"])
            for address in addresses:
                cmd.extend(["-o", "breakpoint set -a 0x" + address])
            cmd.extend(["-o", "continue", "-o", "disassemble -p -c 6"])
        stack = run("stack-" + tag, [*cmd, "-o", "thread backtrace -c 6", exe])
        require("stop reason = breakpoint" in stack and "`" + symbol in stack, tag + ": not executing")
        if op:
            require(re.search(r"stop reason = breakpoint (?!1\.)\d+\.", stack), tag + ": no operation hit")

    for fn in ("nr1_level", "nr2_level", "nf_3", "nxpr_fold_4", "nx_5", "nxls_nx_8_17", "nx_9", "nf_10"):
        witness("base", fn)
    witness("base", "nxls_nx_13_32", r"fmul\s+[^\n]+\n[^\n]+fadd\s+[^\n]+\n[^\n]+str\s+d")
    witness("capture", "bender_native_captured_add", r"fadd\s")
    witness("nil", "nr10_level")
    witness("pair", "nf_3", r"str\s+x\d+, \[x\d+\]\n[^\n]+ldr\s+[^\n]+\n[^\n]+str\s+x\d+, \[x\d+, #0x8\]")
    witness("tuple", "nx_9", r"ldur\s+w\d+, \[x\d+, #-0x10\]\n[^\n]+cbz[^\n]+\n[^\n]+ldr\s+x")
    witness("key", "nx_5", r"bl\s+\S+ <_bender_table_get>")
    for arm in ("default", "declared"):
        fasl = out / (arm + ".fasl")
        policy = ["--eval", "(push :panel-declared *features*)"] if arm == "declared" else []
        run("compile-" + arm, [*panel.SBCL, "--non-interactive", *policy, "--eval",
                               f"(compile-file {json.dumps(str(ports / 'panel.lisp'))} "
                               f":output-file {json.dumps(str(fasl))})"])
        argv = " ".join(json.dumps(x) for x in ["panel", *args])
        run("asm-" + arm, [*panel.SBCL, "--non-interactive", "--eval",
                           f"(setf sb-ext:*posix-argv* '({argv}))", "--load", fasl, "--eval",
                           "(mapc #'disassemble (list #'fib #'tak #'tree #'count-nodes #'hash-lookup "
                           "(adder 3) #'closures #'symbols #'qsort! #'weighted-sum #'sorting #'matrix))"])
        commands[arm] = [*panel.SBCL, "--script", fasl, *args]

    arms = list(commands)
    for arm in arms:
        panel.parse(run("warm-" + arm, commands[arm]), checksums)
    blocks = []
    for i in range(8):
        order = [arms[(i + offset) % 8] for offset in [0, 1, 7, 2, 6, 3, 5, 4]]
        load = os.getloadavg()[0]
        times = {arm: panel.parse(run(f"block-{i}-{arm}", commands[arm]), checksums) for arm in order}
        blocks.append(dict(order=order, load_before=load, load_after=os.getloadavg()[0], ms=times))
    files = [source, ports / "panel.lisp", fixture, Path(__file__), panel.BENDER]
    files.extend(out / arm for arm in SWITCH)
    files.extend(out / (arm + ".fasl") for arm in ("default", "declared"))
    report = dict(bender=run("version", [panel.BENDER, "-v"]).strip(), revision=subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=panel.ROOT, text=True).strip(), host=platform.platform(),
        sbcl=run("sbcl", ["sbcl", "--version"]).strip(), cc=run("cc", ["clang", "--version"]).splitlines()[0],
        cases=panel.CASES, checksums=checksums, switches=SWITCH, blocks=blocks,
        sha256={p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in files},
        median_ms={k: {a: statistics.median(b["ms"][a][k] for b in blocks) for a in arms} for k in panel.CASES})
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report["median_ms"], indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="new evidence directory")
    qualify(parser.parse_args().out.resolve())
