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


def census(cli, work, name, source, control=False):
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
    for arm, length, cfg, loop in (("wpo", "0", "0", "0"), ("leaf", "1", "0", "0"),
                                   ("cfg", "1", "1", "0"), ("loop", "1", "1", "1"),
                                   ("write", "1", "1", "1")):
        target = directory / arm
        with target.with_suffix(".log").open("xb") as log:
            subprocess.run([cli, "--aot", source, "--native", "--no-auto-pgo", "--no-jit",
                            "-c", "-o", target], cwd=ROOT, timeout=240, check=True,
                           stdout=log, stderr=subprocess.STDOUT,
                           env=dict(env, BENDER_WPO_UNBOXED_LENGTH=length,
                                    BENDER_WPO_UNBOXED_LENGTH_CFG=cfg,
                                     BENDER_WPO_UNBOXED_LENGTH_LOOP=loop,
                                     BENDER_WPO_UNBOXED_LENGTH_WRITE=str(int(arm == "write"))))
        native = (directory / (arm + "-native/native.c")).read_bytes()
        sites, branches = native.count(MARKER), native.count(CFG)
        loops, writes = native.count(LOOP), native.count(WRITE)
        if ((sites and length == "0") or (branches and cfg == "0") or (loops and loop == "0")
                or (writes and arm != "write") or not writes <= loops <= branches <= sites):
            raise ValueError(f"{name}/{arm}: unexpected mixed call sites")
        results[arm] = dict(sites=sites, branches=branches, loops=loops, writes=writes,
                            sha256=hashlib.sha256(native).hexdigest())
        if arm in ("loop", "write"):
            lines = target.with_suffix(".log").read_text(errors="replace").splitlines()
            results[arm]["storage_notes"] = [
                line for line in lines if line.startswith("wpo-note ") and "kind=length-loop-storage " in line]
            results[arm]["truncated"] = any(line.startswith("wpo-note-summary ") for line in lines)
    if control and not results[control[0]][control[1]]:
        raise ValueError(f"{name}: missing positive emission control")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="fresh directory for emitted C, build logs and census")
    args = parser.parse_args()
    cli = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve() / "bender"
    with tempfile.TemporaryDirectory(dir=ROOT.parent) as scratch:
        work = args.out.resolve() if args.out else Path(scratch)
        if args.out:
            work.mkdir(parents=True)
        report = {}
        for name, arm, field in (("wpo-unboxed-length", "leaf", "sites"),
                                 ("wpo-unboxed-length-cfg", "cfg", "branches"),
                                  ("wpo-length-loop", "loop", "loops"),
                                  ("wpo-length-write", "write", "writes")):
            source = ROOT / "test/fixtures" / (name + ".ben")
            report[name] = census(cli, work, name, source, control=(arm, field))
        for case in [*(game_case(name) for name in GAME.t.CASES), *extended_cases()]:
            rows = census(cli, work, case.name, case.source)
            report[case.name] = rows
            print(case.name, "sites", rows["leaf"]["sites"], "cfg", rows["cfg"]["branches"],
                  "loops", rows["loop"]["loops"], "writes", rows["write"]["writes"],
                  "storage notes", len(rows["loop"]["storage_notes"]),
                  "distinct outputs",
                  len({row["sha256"] for row in rows.values()}), flush=True)
        (work / "emission.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
