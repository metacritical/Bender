"""AI-authored pi-sum diagnostic: bracket same-fiber queue turns and exact compares."""
import argparse
import json
import math
from pathlib import Path
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
matched = runpy.run_path(str(HERE / "run.py"))
REPO = matched["REPO"]


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"probe site changed: {old}")
    return text.replace(old, new)


def run(root):
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    matched["prepare"](root)
    matched["build"](root, "strips", True)
    original = REPO / "build/c/bender.c"
    src = original.read_text()
    site = "int bender_native_revalidate(BenderFuncDef *d) {"
    src = replace_once(src, site, '#include "turn-profile.h"\n' + site)
    old = "if (!native_structure_matches(d, n)) { d->native_inline_epoch = 0; return 0; }"
    src = replace_once(src, old, """
    uint64_t start = measure_turns ? mach_absolute_time() : 0;
    int matches = native_structure_matches(d, n);
    if (measure_turns) {
        compare_ticks += mach_absolute_time() - start;
        compare_count++;
    }
    if (!matches) { d->native_inline_epoch = 0; return 0; }""")
    resume = "BenderSignal sig = bender_continue_signal(task.fiber, task.value, &res, task.sig);"
    src = replace_once(src, resume, "if (measure_turns) before_resume(task.fiber);\n" + resume +
                       "\nif (measure_turns) after_resume(task.fiber, sig);")
    runtime = root / "runtime.c"
    runtime.write_text(src)
    obj = root / "runtime.o"
    binary = root / "turn-profile"
    builds = [["cc", "-O2", "-std=c99", "-fPIC", "-fvisibility=hidden", "-DBENDER_NATIVE_EXECUTORS",
               "-I", HERE, "-Isrc/include", "-Isrc/conf", "-c", runtime, "-o", obj],
              ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
               "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", root / "strips.c",
               root / "strips-native/native.c", obj, "-lm", "-lpthread", "-ldl", "-o", binary]]
    for cmd in builds:
        subprocess.run(cmd, cwd=REPO, check=True)
    rows = []
    env = matched["env"]()
    env.pop("PI_MEASURE_TURNS", None)
    env.pop("PI_PROFILE", None)
    for block in range(8):
        pair = {}
        for on in ((True, False) if block % 2 else (False, True)):
            p = subprocess.run([binary], cwd=REPO, env=dict(env, **({"PI_MEASURE_TURNS": "1"} if on else {})),
                               text=True, capture_output=True, check=True)
            samples = [s.split() for s in p.stdout.splitlines() if s.startswith("pi ")]
            if len(samples) != 7 or any(v != matched["EXPECTED"] for _, v, _ in samples):
                raise ValueError(f"bad pi-sum output: {p.stdout}")
            ms = [float(t) for _, _, t in samples]
            if not all(math.isfinite(t) and t > 0 for t in ms):
                raise ValueError(f"invalid time: {ms}")
            result = {"kernel_ms": ms}
            if on:
                line, = [s for s in p.stderr.splitlines() if s.startswith("turns ")]
                _, turns, turn_ms, compares, compare_ms, empty_ms = line.split()
                if int(turns) < 200000 or int(compares) < 200000:
                    raise ValueError(f"inactive probe: {line}")
                result.update(turns=int(turns), turn_ms=float(turn_ms), compares=int(compares),
                              compare_ms=float(compare_ms), empty_pair_ms=float(empty_ms))
            pair["on" if on else "off"] = result
        rows.append(pair)
    receipt = {"authorship": "AI-authored same-image diagnostic", "builds": [list(map(str, c)) for c in builds],
               "hashes": {str(p): matched["digest"](p) for p in (original, runtime, binary, root / "strips-native/native.c")},
               "pairs": rows}
    (root / "turns.json").write_text(json.dumps(receipt, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="new scratch directory")
    run(parser.parse_args().directory.resolve())
