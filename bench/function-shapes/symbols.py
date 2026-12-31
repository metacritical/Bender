"""Verify and measure one guarded lowering, outside the corpus capture. AI-authored by OpenAI GPT-6.2 Astra."""
import argparse
import json
import os
from pathlib import Path
import re
import statistics
import sys

from capture import BENDER, BENCH, ROOT, disassemble, run

sys.path.insert(0, str(BENCH / "spec-lisp-panel"))
import run as panel


def qualify(out):
    out.mkdir(parents=True)
    fixture = ROOT / "test/fixtures/panel-symbol-identity.ben"
    source = panel.HERE / "panel.ben"
    common = dict(BENDER_NATIVE_RECURSIVE_FP_COUNT="1", XDG_CACHE_HOME=str(out / "cache"))
    args = [str(v) for pair in panel.CASES.values() for v in pair]
    sums = {}
    for name, (n, calls) in panel.CASES.items():
        values = [panel.reference(name, n, i) for i in range(calls)]
        sums[name] = (values[0], sum(values))
    oracle = run(out, "vm-fixture", [BENDER, "--no-jit", fixture])
    panel.parse(run(out, "vm-panel", [BENDER, "--no-jit", source, *args]), sums)
    code = {}
    for arm, value in [("baseline", "0"), ("identity", "1")]:
        flags = {**common, "BENDER_NATIVE_SYMBOL_IDENTITY": value}
        for file, exe in [(source, arm), (fixture, arm + "-fixture")]:
            run(out, "build-" + exe, [BENDER, "build", file, "--no-pgo", "--no-jit", "--production",
                                      "--no-incremental", "-o", out / exe], **flags)
        image = out / (arm + "-fixture")
        for force in ("0", "1"):
            assert run(out, arm + "-fixture-" + force, [image], BENDER_NATIVE_FORCE_DEOPT=force) == oracle
        code[arm] = (out / (arm + "-native/native.c")).read_text()
    candidate = code["identity"]
    guard = r"if \(bender_checktype\(s\[\d+\], BENDER_SYMBOL\)\) \{\n#if defined\(BENDER_NANBOX_64\).*?\n\} else\n"
    stripped, count = re.subn(guard, "", candidate, flags=re.S)
    assert count == 2 and stripped == code["baseline"], "expected only the two symbol comparisons to change"
    probe = out / "probe"
    run(out, "build-probe", ["clang", "-std=c99", "-O3", "-ffp-contract=off", "-UNDEBUG",
        "-I", ROOT / "build", "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
        "-iquote", ROOT / "src/core", "-I", out / "identity-fixture-native",
        ROOT / "test/panel-symbol-entry.c", ROOT / "build/libbender.a", "-lm", "-lpthread", "-ldl",
        *[v for lib in ("Metal", "Foundation", "MetalPerformanceShaders", "MetalPerformanceShadersGraph", "IOSurface")
          for v in ("-framework", lib)], "-o", probe])
    run(out, "entry-probe", [probe])

    disassemble(out, out / "identity", "symbols-disasm", ["nx_9"])
    asm = (out / "symbols-disasm.log").read_text()
    addresses = re.findall(r"^([0-9a-f]+):\s+cmp\s+x\d+, x\d+\n[^\n]*\bmov\b[^\n]*\n[^\n]*\bcinc\b[^\n]*, eq", asm, re.M)
    assert len(addresses) == 2, "inspect the linked identity compares on this compiler"
    cmds = ["lldb", "--batch", "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
            "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false", "-o", "breakpoint set -n nx_9",
            "-o", "run " + " ".join(args), "-o", "breakpoint disable 1"]
    for address in addresses:
        cmds.extend(["-o", "breakpoint set -a 0x" + address])
    trace = run(out, "identity-hit", [*cmds, "-o", "continue", "-o", "disassemble -p -c 4", out / "identity"])
    assert re.search(r"stop reason = breakpoint [23]\.", trace)
    samples = []
    for arm in code:
        panel.parse(run(out, "warm-" + arm, [out / arm, *args]), sums)
    for i in range(12):
        order = list(code) if not i % 2 else list(reversed(code))
        samples.append({arm: panel.parse(run(out, f"block-{i}-{arm}", [out / arm, *args]), sums) for arm in order})
    medians = {name: {arm: statistics.median(row[arm][name] for row in samples) for arm in code}
               for name in panel.CASES}
    wins = sum(row["identity"]["symbols"] < row["baseline"]["symbols"] for row in samples)
    (out / "results.json").write_text(json.dumps(dict(samples=samples, median_ms=medians, symbol_wins=wins,
        checksums=sums, load_after=os.getloadavg()), indent=2) + "\n")
    print("symbols:", medians["symbols"], f"{wins}/{len(samples)} paired wins")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    qualify(parser.parse_args().out.resolve())
