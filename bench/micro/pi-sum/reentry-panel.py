"""AI-authored paired pi-sum and eight-workload checks for the opcode re-entry cache."""
import argparse
import json
from pathlib import Path
import runpy
import statistics
import subprocess

HERE = Path(__file__).resolve().parent
pi = runpy.run_path(str(HERE / "run.py"))
suite = runpy.run_path(str(HERE.parent / "vm-pgo/run.py"))
REPO = pi["REPO"]


def run(root, previous_pi, previous_suite):
    root.mkdir(parents=True, exist_ok=False)
    env = pi["env"]()
    env.pop("PI_PROFILE", None)
    env.pop("PI_RESCAN", None)
    env["OMP_NUM_THREADS"] = "1"
    builds = []

    def build(args):
        builds.append(list(map(str, args)))
        subprocess.run(args, cwd=REPO, check=True)

    def relink(name, previous, runtime):
        binary = root / name
        build(["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
               "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", str(previous) + ".c",
               str(previous) + "-native/native.c", runtime, "-lm", "-lpthread", "-o", binary])
        return binary

    # Both production candidates use exactly the previous executable's image
    # and executor C. Only the linked runtime archive changes.
    lib = REPO / "build/libbender.a"
    new_pi = relink("pi-candidate", previous_pi, lib)
    new_suite = relink("suite-candidate", previous_suite, lib)
    root_pi = previous_pi.parent
    jcmd = pi["commands"](root_pi)["julia"]
    panel = root / "matched"
    panel.mkdir()
    pi["panel"](panel, {"julia": jcmd, "previous": [previous_pi], "candidate": [new_pi]})

    # Same-image switch to separate a saved opcode scan from build/layout noise.
    # Its result is a causal control, not the production candidate's wall time.
    source = (REPO / "build/c/bender.c").read_text()
    site = "if (d->native_verified == n) proof = &last;"
    decl = "/* VM region re-entry validation for a definition with a descriptor set:"
    if source.count(site) != 1 or source.count(decl) != 1:
        raise ValueError("re-entry control site changed")
    src = root / "switch.c"
    src.write_text(source.replace(decl, """
static int pi_reuse;
__attribute__((constructor)) static void pi_select_reuse(void) { pi_reuse = !getenv("PI_RESCAN"); }
""" + decl).replace(site, "if (pi_reuse && d->native_verified == n) proof = &last;"))
    obj = root / "switch.o"
    build(["cc", "-O2", "-std=c99", "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS",
           "-Isrc/include", "-Isrc/conf", "-c", src, "-o", obj])
    switched = relink("pi-switch", previous_pi, obj)
    pairs = []
    for i in range(16):
        pair = {}
        for name in (("rescan", "reuse") if i % 2 == 0 else ("reuse", "rescan")):
            p = subprocess.run([switched], cwd=REPO, env=dict(env, **({"PI_RESCAN": "1"} if name == "rescan" else {})),
                               text=True, capture_output=True, check=True)
            rows = [s.split() for s in p.stdout.splitlines() if s.startswith("pi ")]
            if len(rows) != pi["SAMPLES"] or any(v != pi["EXPECTED"] or not 0 < float(ms) < 60000 for _, v, ms in rows):
                raise ValueError(f"invalid switched pi output: {rows}")
            pair[name] = [float(ms) for _, _, ms in rows]
        pairs.append(pair)

    expected = json.loads((HERE.parent / "aot/results-2026-12-01.json").read_text())["validation"]["vm"]
    arms = {"previous": previous_suite, "candidate": new_suite}
    checks = {}
    for name, binary in arms.items():
        dest = root / f"{name}.txt"
        lines = subprocess.check_output([binary], env=dict(env, BENDER_MICRO_CHECK_FILE=str(dest)), text=True).splitlines()
        values = [s.split(",")[1:] for s in lines if s.startswith("check,")]
        checks[name] = dict(values=dict(values), print_bytes=dest.stat().st_size, print_sha256=pi["digest"](dest))
        if len(values) != len(suite["NAMES"]) or checks[name] != expected:
            raise ValueError(f"failed suite verification: {name} {checks[name]}")
    blocks = []
    for i in range(8):
        order = list(arms) if i % 2 == 0 else reversed(arms)
        blocks.append({name: suite["run_suite"]([arms[name]], "bender", env) for name in order})
    files = [previous_pi, previous_suite, new_pi, new_suite, switched, src, lib]
    for base in (previous_pi, previous_suite):
        files.extend([Path(str(base) + ".c"), Path(str(base) + "-native/native.c")])
    receipt = {"authorship": "AI-authored experiment", "builds": builds, "hashes": {str(p): pi["digest"](p) for p in files},
               "matched": json.loads((panel / "panel.json").read_text()), "same_binary": pairs,
               "suite_checks": checks, "suite_blocks": blocks}
    (root / "results.json").write_text(json.dumps(receipt, indent=2) + "\n")
    for name in suite["NAMES"]:
        print(name, *(statistics.median(b[a]["kernel_ms"][name] for b in blocks) for a in arms))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("previous_pi", type=Path, help="previous strips executable from matched pi prepare")
    parser.add_argument("previous_suite", type=Path, help="previous native-strips executable from aot/run.py")
    args = parser.parse_args()
    run(args.output.resolve(), args.previous_pi.resolve(), args.previous_suite.resolve())
