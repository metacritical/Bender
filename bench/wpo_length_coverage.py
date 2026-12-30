"""AI-authored census of emitted C for array calls and opt-in typed result regions.

Run `python3 -B bench/wpo_length_coverage.py --result-regions --out NEW_DIR`
for paired region-off/on builds of the 14 applications. Requires a current
native-executors build (WPO_MACHINE_BUILD can override its directory). No
linking, workload execution, or timing.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from bench_all import PASSES, ROOT
from wpo_semantic_coverage import machine_emission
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
CAPTURES = b"/* WPO shared numeric captures */"
NUMERIC = b"/* WPO shared unboxed numeric call */"
REGION = b"/* WPO typed result region */"
CALL_MARKERS = re.compile(b"(" + re.escape(NUMERIC) + b"|" + re.escape(SHARED) + b")")
HELPER_BODY = re.compile(rb"^NX_WPO_UNBOXED_NOINLINE static (?:int|double) nx_wpo_unboxed_\d+\(", re.M)

# Each arm has a matching result-region-off build. Combined opts into signed
# storage, exact math, multiple writers and AOT machine frames.
# AI-authored by OpenAI GPT-6.2 Sol Fast.
REGION_ARMS = {
    "numeric": (),
    "shared-binary64": ("GLOBAL_ARRAYS",),
    "shared-signed": ("GLOBAL_ARRAYS", "UNBOXED_LENGTH_I32"),
    "combined": ("GLOBAL_ARRAYS", "UNBOXED_LENGTH_I32", "ARRAY_MATH", "ARRAY_MULTI",
                 "AOT_MACHINE", "AOT_RECOVERY"),
}
HELPER_KINDS = ("numeric", "shared-binary64", "shared-i32")


def emission_env(directory, control):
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
    return env


def emit_native(cli, target, source, env):
    with target.with_suffix(".log").open("xb") as log:
        subprocess.run([cli, "--aot", source, "--native", "--no-auto-pgo", "--no-jit",
                        "-c", "-o", target], cwd=ROOT, timeout=240, check=True,
                       stdout=log, stderr=subprocess.STDOUT, env=env)
    return (target.parent / (target.name + "-native/native.c")).read_bytes()


def census(cli, work, name, source, control=False, shared=False):
    directory = work / name
    directory.mkdir()
    env = emission_env(directory, control)
    results = {}
    # Compare each storage choice against the same production WPO options.
    # AI-authored by OpenAI GPT-6.3 Astra.
    arms = (("wpo", "shared", "signed", "math", "multi", "both", "captures") if shared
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
                         BENDER_WPO_ARRAY_MULTI=str(int(arm in ("multi", "both", "captures"))),
                         BENDER_WPO_ARRAY_CAPTURES=str(int(arm == "captures")),
                         BENDER_WPO_UNBOXED_LENGTH_I32=str(int(arm == "signed")))
        target = directory / arm
        native = emit_native(cli, target, source, {**env, **flags})
        sites, branches = native.count(SHARED if shared else MARKER), native.count(CFG)
        loops, writes = native.count(LOOP), native.count(WRITE)
        signed, acyclic = native.count(SIGNED), native.count(ACYCLIC)
        math, multi = native.count(MATH), native.count(MULTI)
        captures = native.count(CAPTURES)
        if ((sites and arm == "wpo") or (branches and arm == "leaf") or (loops and arm == "cfg")
                or (math and arm not in ("math", "both")) or (multi and arm not in ("multi", "both", "captures"))
                or (captures and arm != "captures") or captures > sites
                or math > sites or multi > writes
                or (writes and not enabled and arm != "write") or (signed and arm != "signed")
                or not signed <= writes <= loops + acyclic <= branches <= sites
                or (MARKER if shared else SHARED) in native
                or (acyclic and not enabled) or (shared and not sites == branches == loops + acyclic)):
            raise ValueError(f"{name}/{arm}: unexpected mixed call sites")
        results[arm] = dict(sites=sites, branches=branches, loops=loops, writes=writes,
                            sha256=hashlib.sha256(native).hexdigest())
        if shared:
            results[arm].update(signed=signed, acyclic=acyclic, math=math, multi=multi,
                                captures=captures, flags=flags)
        if arm in ("loop", "write") or enabled:
            lines = target.with_suffix(".log").read_text(errors="replace").splitlines()
            note = "kind=shared-array-storage " if shared else "kind=length-loop-storage "
            results[arm]["storage_notes"] = [
                line for line in lines if line.startswith("wpo-note ") and note in line]
            results[arm]["truncated"] = any(line.startswith("wpo-note-summary ") for line in lines)
    if control and not results[control[0]][control[1]]:
        raise ValueError(f"{name}: missing positive emission control")
    if shared and control and name == "wpo-array-captures":
        if results["captures"]["captures"] != 1 or not any(
                "guarded-captures=2" in line for line in results["captures"]["storage_notes"]):
            raise ValueError(f"{name}: expected one emitted capture site and two guarded loads")
    elif shared and control and name == "wpo-array-multi":
        for arm, want in {"math": (1, 0), "multi": (0, 1), "both": (2, 2)}.items():
            if (results[arm]["math"], results[arm]["multi"]) != want:
                raise ValueError(f"{name}/{arm}: missing independent or combined helper")
    elif shared and control:
        for arm in ("shared", "signed"):
            row = results[arm]
            if not 0 < row["writes"] < row["sites"] or not row["storage_notes"]:
                raise ValueError(f"{name}/{arm}: missing reader, writer or storage diagnostic")
    return results


def result_region_sites(native, label):
    """Count the guarded helper call and any continuation it seeds separately."""
    helpers = dict.fromkeys(HELPER_KINDS, 0)
    regions = dict.fromkeys(HELPER_KINDS, 0)
    pieces = CALL_MARKERS.split(native)
    for marker, fragment in zip(pieces[1::2], pieces[2::2]):
        block, boundary, _ = fragment.partition(b"\n  NX_BOUNDARY(")
        entered = block.count(b"NX_RESULT_ENTER();")
        if not boundary or entered != block.count(REGION) or entered > 1:
            raise ValueError(f"{label}: malformed guarded helper or result region")
        if marker == NUMERIC:
            kind = "numeric"
        else:
            # The i32 helper still supplies a double to the caller region.
            kind = "shared-i32" if SIGNED in block else "shared-binary64"
        helpers[kind] += 1
        regions[kind] += entered
    if (sum(regions.values()) != native.count(REGION)
            or sum(regions.values()) != native.count(b"NX_RESULT_ENTER();")
            or helpers["shared-i32"] != native.count(SIGNED)):
        raise ValueError(f"{label}: helper or region markers outside a guarded call")
    return helpers, regions


def region_census(cli, directory, source, *, control=False, arms=tuple(REGION_ARMS)):
    directory.mkdir()
    env = emission_env(directory, control)
    env["BENDER_NATIVE_EXECUTORS"] = "1"
    results = {}
    for arm in arms:
        pair = {}
        results[arm] = pair
        options = REGION_ARMS[arm]
        switches = {"BENDER_WPO_" + key: str(int(key in options))
                    for key in REGION_ARMS["combined"]}
        for toggle in ("off", "on"):
            enabled = toggle == "on"
            target = directory / f"{arm}-{toggle}"
            flags = {**switches, "BENDER_WPO_RESULT_REGIONS": str(int(enabled))}
            native = emit_native(cli, target, source, {**env, **flags})
            label = f"{directory.name}/{target.name}"
            log = target.with_suffix(".log").read_text(errors="replace")
            machine = machine_emission(native, log)
            helpers, regions = result_region_sites(native, label)
            math, multi = native.count(MATH), native.count(MULTI)
            if ((not enabled and any(regions.values()))
                    or (machine["frames"] and "AOT_MACHINE" not in options)
                    or (helpers["shared-i32"] and "UNBOXED_LENGTH_I32" not in options)
                    or (helpers["shared-binary64"] and "GLOBAL_ARRAYS" not in options)
                    or (math and "ARRAY_MATH" not in options)
                    or (multi and "ARRAY_MULTI" not in options)):
                raise ValueError(f"{label}: emitted code for a disabled pass")
            pair[toggle] = dict(flags=flags, sha256=machine["native-c-sha256"],
                                helper_bodies=len(HELPER_BODY.findall(native)), helper_sites=helpers,
                                typed_result_regions=regions, machine_frames=machine["frames"],
                                exact_math_sites=math, multiwriter_sites=multi)
        for field in ("helper_bodies", "helper_sites", "machine_frames",
                      "exact_math_sites", "multiwriter_sites"):
            if pair["off"][field] != pair["on"][field]:
                raise ValueError(f"{directory.name}/{arm}: toggling result regions changed {field}")
    return results


def result_region_panel(cli, work, cases):
    if len(cases) != 14 or len({case.name for case in cases}) != 14:
        raise ValueError("expected nine Game and five extended applications")

    fixtures = ROOT / "test/fixtures"
    result_control = region_census(cli, work / "wpo-result-region",
                                   fixtures / "wpo-result-region.ben", control=True)
    for arm, kind in {"numeric": "numeric", "shared-binary64": "shared-binary64",
                      "shared-signed": "shared-i32", "combined": "shared-i32"}.items():
        if not result_control[arm]["on"]["typed_result_regions"][kind]:
            raise ValueError(f"wpo-result-region/{arm}: missing positive {kind} region control")
    machine_control = region_census(cli, work / "wpo-aot-machine",
                                    fixtures / "wpo-aot-machine.ben", control=True, arms=("combined",))
    if not machine_control["combined"]["off"]["machine_frames"]:
        raise ValueError("wpo-aot-machine/combined: missing positive machine-frame control")

    applications = {}
    for case in cases:
        rows = region_census(cli, work / case.name, case.source)
        applications[case.name] = rows
        for arm, pair in rows.items():
            row = pair["on"]
            print(case.name, arm, "typed result regions", row["typed_result_regions"],
                  "guarded helper sites", sum(row["helper_sites"].values()),
                  "machine C frames", len(row["machine_frames"]), flush=True)
    report = dict(controls={"wpo-result-region": result_control, "wpo-aot-machine": machine_control},
                  applications=applications)
    (work / "result-region-emission.json").write_text(json.dumps(report, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="fresh directory for emitted C, build logs and census")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--shared", action="store_true", help="compare WPO, shared arrays, signed, math and multiwriter variants")
    mode.add_argument("--result-regions", action="store_true",
                      help="compare typed result regions off/on for numeric and shared-array variants")
    args = parser.parse_args()
    cli = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve() / "bender"
    with tempfile.TemporaryDirectory(dir=ROOT.parent) as scratch:
        work = args.out.resolve() if args.out else Path(scratch)
        if args.out:
            work.mkdir(parents=True)
        if args.result_regions:
            cases = [*(game_case(name) for name in GAME.t.CASES), *extended_cases()]
            result_region_panel(cli, work, cases)
            return
        report = {}
        controls = (("wpo-unboxed-length", "leaf", "sites"),
                    ("wpo-unboxed-length-cfg", "cfg", "branches"),
                    ("wpo-length-loop", "loop", "loops"),
                    ("wpo-length-write", "write", "writes"))
        if args.shared:
            controls = (("wpo-shared-arrays", "signed", "signed"), ("wpo-array-multi", "both", "multi"),
                        ("wpo-array-captures", "captures", "captures"))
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
                      "capture sites with multi", rows["captures"]["captures"],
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
