"""AI-authored, unscored correctness checks for the scratch pi renewal prototype."""

import argparse
import filecmp
import json
from pathlib import Path
import re
import runpy
import subprocess


HERE = Path(__file__).resolve().parent
PI = runpy.run_path(str(HERE / "run.py"))
REPO = PI["REPO"]
ARMS = {"bounce": {}, "renew": {"PI_RENEW": "1"}}
COUNT_FIELDS = ("physical_returns", "virtual_renewals", "run_vm_entries", "logical_latch_admissions")
LINK_FLAGS = ("-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
              "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include")


def launch(binary, label, out, env):
    proc = subprocess.run([binary], cwd=REPO, env=env, text=True, capture_output=True, timeout=30)
    (out / f"{label}.stdout").write_text(proc.stdout)
    (out / f"{label}.stderr").write_text(proc.stderr)
    proc.check_returncode()
    return proc


def answers(proc, label, kind, count, columns):
    rows = [line.split() for line in proc.stdout.splitlines()]
    if len(rows) != count or any(len(row) != columns or row[:2] != [kind, PI["EXPECTED"]] for row in rows):
        raise ValueError(f"{label}: expected {count} exact {kind} answers, got {proc.stdout!r}")
    return [row[1] for row in rows]


def counts(proc, label):
    rows = [line for line in proc.stderr.splitlines() if line.startswith("renew-count")]
    match = re.fullmatch(r"renew-count ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+)",
                         rows[0]) if len(rows) == 1 else None
    if not match:
        raise ValueError(f"{label}: expected one renew-count record, got {rows!r}")
    return dict(zip(COUNT_FIELDS, map(int, match.groups())))


def check_witness(root, out, env, reference):
    traces = {arm: out / f"{arm}.bin" for arm in ARMS}
    records = {}
    for arm, settings in ARMS.items():
        label = f"witness-{arm}"
        proc = launch(root / "witness", label, out, dict(env, **settings, PI_RENEW_TRACE=str(traces[arm])))
        records[arm] = {"answers": answers(proc, label, "pi", PI["SAMPLES"], 3), **counts(proc, label)}
    bounce, renew = (records[arm] for arm in ARMS)
    physical = bounce["physical_returns"]
    if (bounce["virtual_renewals"] or not 0 < physical == renew["physical_returns"] + renew["virtual_renewals"]
            or 10 * renew["physical_returns"] >= physical):
        raise ValueError(f"renewal did not preserve logical quanta and cut physical returns by >90%: {records}")
    # The current shortcut still re-enters run_vm on the active fiber stack.
    if not 0 < bounce["run_vm_entries"] == renew["run_vm_entries"]:
        raise ValueError(f"unexpected change in real run_vm entries: {records}")
    if not 0 < renew["virtual_renewals"] <= renew["logical_latch_admissions"] == bounce["logical_latch_admissions"]:
        raise ValueError(f"tagged latch accounting changed: {records}")

    if not filecmp.cmp(traces["bounce"], traces["renew"], shallow=False):
        raise ValueError("bounce and renewal logical park traces differ")
    trace = {"bytes": traces["bounce"].stat().st_size, "sha256": PI["digest"](traces["bounce"])}
    if reference is None:
        expected = json.loads((HERE / "results-2026-12-02/turn-bounded-checks.json").read_text())["trace"]["bounce"]
        if trace != expected:
            raise ValueError(f"park trace differs from the historical pi reference: {trace} != {expected}")
    elif not filecmp.cmp(traces["bounce"], reference, shallow=False):
        raise ValueError(f"park trace differs from {reference}")

    # These negatives avoid timing: no quanta at all, or a fairness-check
    # boundary at every turn (regardless of whether its clock gate would poll).
    label = "witness-cooperative"
    proc = launch(root / "witness", label, out, dict(env, PI_RENEW="1", BENDER_TIMESLICE="0"))
    cooperative = {"answers": answers(proc, label, "pi", PI["SAMPLES"], 3), **counts(proc, label)}
    if cooperative["physical_returns"] or cooperative["virtual_renewals"]:
        raise ValueError(f"cooperative pi recorded a quantum: {cooperative}")
    label = "witness-fairness-every-turn"
    proc = launch(root / "witness", label, out, dict(env, PI_RENEW="1", BENDER_SCHED_FAIRTICK="1"))
    fairness = {"answers": answers(proc, label, "pi", PI["SAMPLES"], 3), **counts(proc, label)}
    if fairness["virtual_renewals"] or fairness["physical_returns"] != physical:
        raise ValueError(f"renewal bypassed a fairness-check boundary: {fairness}")
    return dict(records, cooperative=cooperative, fairness=fairness, trace=trace)


def link(binary, flags, sources, runtime, out, env):
    cmd = list(map(str, ["cc", *flags, *sources, runtime, "-lm", "-lpthread", "-ldl", "-o", binary]))
    proc = subprocess.run(cmd, cwd=REPO, env=env, text=True, capture_output=True, timeout=90)
    (out / f"{binary.name}.link.log").write_text(proc.stdout + proc.stderr)
    proc.check_returncode()
    return cmd


def check_host(root, out, env):
    binary = out / "host"
    cmd = link(binary, ("-O2", "-Isrc/include", "-Isrc/core", "-Isrc/conf", "-DBENDER_NATIVE_EXECUTORS"),
               [HERE / "scheduler-host-check.c"], root / "switch.o", out, env)
    results = {}
    for arm, settings in ARMS.items():
        results[arm] = launch(binary, f"host-{arm}", out, dict(env, **settings)).stdout.strip()
    # The host reaches only public APIs: PI_RENEW must not alter their output.
    if results["bounce"] != results["renew"] or not re.fullmatch(
            r"host checks: [1-9][0-9]* parked turns, queued GC, direct and driven interrupt/ack/resume passed",
            results["bounce"]):
        raise ValueError(f"public host checks changed: {results}")
    return {"link": cmd, "checks": results["bounce"]}


def check_peer(root, out, env, peer, prototype):
    hooks = runpy.run_path(str(prototype))
    units = []
    for source, dest, hook in ((Path(f"{peer}.c"), "peer-image.c", "image"),
                               (Path(f"{peer}-native/native.c"), "peer-native.c", "executor")):
        original = source.read_text()
        transformed = hooks[hook](original)
        if not isinstance(transformed, str) or transformed == original:
            raise ValueError(f"{prototype.name}:{hook} did not transform {source}")
        unit = out / dest
        unit.write_text(transformed)
        units.append(unit)
    binary = out / "peer"
    # A witness counts only the private target. Require a tagged latch so the
    # peer cannot silently pass by running on the ordinary public driver.
    cmd = link(binary, LINK_FLAGS, units, root / "witness.o", out, env)
    results = {}
    for arm, settings in ARMS.items():
        label = f"peer-{arm}"
        proc = launch(binary, label, out, dict(env, **settings))
        # peer.ben itself asserts peer and timer progress within each pi call.
        results[arm] = {"answers": answers(proc, label, "peer", 8, 5), **counts(proc, label)}
        if not results[arm]["logical_latch_admissions"] or not results[arm]["physical_returns"]:
            raise ValueError(f"{label}: did not exercise the private driver and its physical fallback: {results[arm]}")
    if results["bounce"]["virtual_renewals"]:
        raise ValueError(f"peer renewed with the switch off: {results['bounce']}")
    return {"link": cmd, "checks": results}


def run(root, out, peer, prototype, reference):
    env = dict(PI["env"](), BENDER_ROOT_TURN_REUSE="1")
    for key in ("PI_RENEW", "PI_RENEW_TRACE", "PI_PROFILE", "PI_FUSE_TURN", "PI_MEASURE_TURNS", "PI_RESCAN"):
        env.pop(key, None)
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    receipt = {"authorship": "AI-authored scratch renewal checks"}
    results = {}
    for binary, arm in (("previous", "bounce"), ("switch", "bounce"), ("switch", "renew")):
        label = f"{binary}-{arm}"
        proc = launch(root / binary, label, out, dict(env, **ARMS[arm]))
        results[label] = answers(proc, label, "pi", PI["SAMPLES"], 3)
    receipt["pi"] = results
    receipt["witness"] = check_witness(root, out, env, reference)
    receipt["host"] = check_host(root, out, env)
    receipt["peer"] = check_peer(root, out, env, peer, prototype)
    results_file = out / "checks.json"
    results_file.write_text(json.dumps(receipt, indent=2) + "\n")
    print(results_file)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scratch", type=Path, help="build directory containing previous, switch, witness and objects")
    parser.add_argument("--out", type=Path, help="new results directory (default: SCRATCH/renewal-check)")
    parser.add_argument("--artifact-root", type=Path, help="original artifact parent (default: SCRATCH's parent)")
    parser.add_argument("--peer", type=Path, help="generated peer base (default: ARTIFACT_ROOT/peer/peer)")
    parser.add_argument("--prototype", type=Path, default=HERE / "quantum-renewal.py",
                        help="prototype script exporting image(text) and executor(text)")
    parser.add_argument("--trace-reference", type=Path, help="reference binary trace (default: historical trace receipt)")
    args = parser.parse_args()
    root = args.scratch.resolve()
    artifact = args.artifact_root or root.parent
    run(root, (args.out or root / "renewal-check").resolve(), (args.peer or artifact / "peer/peer").resolve(),
        args.prototype.resolve(), args.trace_reference.resolve() if args.trace_reference else None)
