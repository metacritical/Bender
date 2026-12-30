"""AI-authored emission census for mixed array-length calls. No timing or execution."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from bench_all import PASSES, ROOT
from wpo_sites import GAME, extended_cases, game_case


MARKER = b"/* WPO guarded array length call */"
CFG = b"/* WPO mixed SSA length CFG */"
LOOP = b"/* WPO mixed SSA length loop */"
WRITE = b"/* WPO mixed SSA length write */"
SHARED = b"/* WPO shared array storage */"
ACYCLIC = b"/* WPO shared array acyclic */"
SIGNED = b"/* WPO checked i32 array write */"
MATH = b"/* WPO shared exact math */"
MULTI = b"/* WPO shared multiple writers */"


def census(cli, work, name, source, control=False, shared=False):
    directory = work / name
    directory.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "WPO_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), TMPDIR=str(directory),
               XDG_CACHE_HOME=str(directory), BENDER_JIT="off", BENDER_NO_PROFILE="1",
               BENDER_WPO_INCREMENTAL="0", BENDER_WPO_PGO="1", BENDER_WPO_SPEC="1",
               BENDER_WPO_NOTES="1")
    env.update({"BENDER_WPO_" + key: "1" for key in PASSES})
    if control:
        # Keep ordinary boxed call sites available for the witness programs.
        env.update(BENDER_EXECUTOR_LEAF_MIN_CALLS="0", BENDER_NATIVE_S1A="0",
                   BENDER_NATIVE_S4="0", BENDER_NATIVE_CONT_STATIC="0",
                   BENDER_NATIVE_MAIN_REGION="0", BENDER_NATIVE_PRIVATE_CALLS="0",
                   BENDER_NATIVE_SCALAR_STRIPS="0", BENDER_NATIVE_LOOP_STRIP="0",
                   BENDER_NATIVE_LOOP_STRIPS="0")
    results = {}
    # Compare each storage choice against the same production WPO options.
    # AI-authored by OpenAI GPT-6.3 Astra.
    arms = (("wpo", "shared", "signed", "math", "multi", "both") if shared
            else ("wpo", "leaf", "cfg", "loop", "write"))
    for arm in arms:
        enabled = shared and arm != "wpo"
        flags = {
            "BENDER_WPO_UNBOXED_LENGTH": str(int(arm in ("leaf", "cfg", "loop", "write"))),
            "BENDER_WPO_UNBOXED_LENGTH_CFG": str(int(arm in ("cfg", "loop", "write"))),
            "BENDER_WPO_UNBOXED_LENGTH_LOOP": str(int(arm in ("loop", "write"))),
            "BENDER_WPO_UNBOXED_LENGTH_WRITE": str(int(arm == "write")),
        }
        if shared:
            flags.update(BENDER_WPO_GLOBAL_ARRAYS=str(int(enabled)),
                         BENDER_WPO_ARRAY_MATH=str(int(arm in ("math", "both"))),
                         BENDER_WPO_ARRAY_MULTI=str(int(arm in ("multi", "both"))),
                         BENDER_WPO_UNBOXED_LENGTH_I32=str(int(arm == "signed")))
        target = directory / arm
        with target.with_suffix(".log").open("xb") as log:
            subprocess.run([cli, "--aot", source, "--native", "--no-auto-pgo", "--no-jit",
                            "-c", "-o", target], cwd=ROOT, timeout=240, check=True,
                           stdout=log, stderr=subprocess.STDOUT,
                            env={**env, **flags})
        native = (directory / (arm + "-native/native.c")).read_bytes()
        sites, branches = native.count(SHARED if shared else MARKER), native.count(CFG)
        loops, writes = native.count(LOOP), native.count(WRITE)
        signed, acyclic = native.count(SIGNED), native.count(ACYCLIC)
        math, multi = native.count(MATH), native.count(MULTI)
        if ((sites and arm == "wpo") or (branches and arm == "leaf") or (loops and arm == "cfg")
                or (math and arm not in ("math", "both")) or (multi and arm not in ("multi", "both"))
                or math > sites or multi > writes
                or (writes and not enabled and arm != "write") or (signed and arm != "signed")
                or not signed <= writes <= loops + acyclic <= branches <= sites
                or (MARKER if shared else SHARED) in native
                or (acyclic and not enabled) or (shared and not sites == branches == loops + acyclic)):
            raise ValueError(f"{name}/{arm}: unexpected mixed call sites")
        results[arm] = dict(sites=sites, branches=branches, loops=loops, writes=writes,
                            sha256=hashlib.sha256(native).hexdigest())
        if shared:
            results[arm].update(signed=signed, acyclic=acyclic, math=math, multi=multi, flags=flags)
        if arm in ("loop", "write") or enabled:
            lines = target.with_suffix(".log").read_text(errors="replace").splitlines()
            note = "kind=shared-array-storage " if shared else "kind=length-loop-storage "
            results[arm]["storage_notes"] = [
                line for line in lines if line.startswith("wpo-note ") and note in line]
            results[arm]["truncated"] = any(line.startswith("wpo-note-summary ") for line in lines)
    if control and not results[control[0]][control[1]]:
        raise ValueError(f"{name}: missing positive emission control")
    if shared and control and name == "wpo-array-multi":
        for arm, want in {"math": (1, 0), "multi": (0, 1), "both": (2, 2)}.items():
            if (results[arm]["math"], results[arm]["multi"]) != want:
                raise ValueError(f"{name}/{arm}: missing independent or combined helper")
    elif shared and control:
        for arm in ("shared", "signed"):
            row = results[arm]
            if not 0 < row["writes"] < row["sites"] or not row["storage_notes"]:
                raise ValueError(f"{name}/{arm}: missing reader, writer or storage diagnostic")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="fresh directory for emitted C, build logs and census")
    parser.add_argument("--shared", action="store_true", help="compare WPO, shared arrays, signed, math and multiwriter variants")
    args = parser.parse_args()
    cli = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve() / "bender"
    with tempfile.TemporaryDirectory(dir=ROOT.parent) as scratch:
        work = args.out.resolve() if args.out else Path(scratch)
        if args.out:
            work.mkdir(parents=True)
        report = {}
        controls = (("wpo-unboxed-length", "leaf", "sites"),
                    ("wpo-unboxed-length-cfg", "cfg", "branches"),
                    ("wpo-length-loop", "loop", "loops"),
                    ("wpo-length-write", "write", "writes"))
        if args.shared:
            controls = (("wpo-shared-arrays", "signed", "signed"), ("wpo-array-multi", "both", "multi"))
        for name, arm, field in controls:
            source = ROOT / "test/fixtures" / (name + ".ben")
            report[name] = census(cli, work, name, source, control=(arm, field), shared=args.shared)
        for case in [*(game_case(name) for name in GAME.t.CASES), *extended_cases()]:
            rows = census(cli, work, case.name, case.source, shared=args.shared)
            report[case.name] = rows
            if args.shared:
                print(case.name, "shared sites", rows["shared"]["sites"], "writes", rows["shared"]["writes"],
                       "signed sites", rows["signed"]["signed"], "storage notes", len(rows["shared"]["storage_notes"]),
                      "math alone", rows["math"]["math"], "multi alone", rows["multi"]["multi"],
                      "both (math, multi)", (rows["both"]["math"], rows["both"]["multi"]),
                      "distinct outputs", len({row["sha256"] for row in rows.values()}), flush=True)
                continue
            print(case.name, "sites", rows["leaf"]["sites"], "cfg", rows["cfg"]["branches"],
                  "loops", rows["loop"]["loops"], "writes", rows["write"]["writes"],
                  "storage notes", len(rows["loop"]["storage_notes"]),
                  "distinct outputs",
                  len({row["sha256"] for row in rows.values()}), flush=True)
        (work / "emission.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
