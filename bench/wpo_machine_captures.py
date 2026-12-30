"""Compare guarded machine captures on the unchanged Game Mandelbrot sources.

AI-authored by OpenAI GPT-6.2 Sol Fast. Requires Python 3, Clang, and a
native-executor build on macOS/Linux. AArch64 builds that emit the physical
leaf also require an AArch64-capable objdump.

    make CC=clang NATIVE_EXECUTORS=1 bench-wpo-machine-captures ARGS="--out NEW_DIR"

Add --verify-only inside ARGS to qualify both inputs without collecting timings.
Ordinary WPO keeps the direct helper. The three frame arms share the same
runtime inliner exclusion; a separate probe checks normal helper priority.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
from time import perf_counter_ns

from benchmarksgame.game_pbm_reference import check_pbm, pbm_reference
from wpo_aot_loops import linked_arm64, orders


ROOT = Path(__file__).resolve().parents[1]
BENDER = ROOT / "build/bender"
GAME = ROOT / "bench/benchmarksgame"
SOURCE = GAME / "mandelbrot.ben"
C_SOURCE = GAME / "ports/c/mandelbrot.c"
FIXTURE = GAME / "expected/mandelbrot.200.out"
SIZES = (200, 1600)
HOT = "mandel-iter"
CAPTURE_GUARD = "/* WPO machine capture guard */"
AOT_ARMS = {
    "wpo": (0, 0, 0, 0),
    "machine-recovery": (1, 1, 0, 0),
    "captures": (1, 1, 1, 0),
    "captures-arm64": (1, 1, 1, 1),
}
SWITCHES = ("AOT_MACHINE", "AOT_RECOVERY", "MACHINE_CAPTURES", "AOT_MACHINE_ARM64")
ARMS = (*AOT_ARMS, "c")
CONTRASTS = (
    ("machine-recovery", "wpo"),
    ("captures", "machine-recovery"),
    ("captures-arm64", "captures"),
    ("captures", "c"),
    ("captures-arm64", "c"),
)
FORCED = {"BENDER_NATIVE_FORCE_DEOPT": "1"}
# The inline helper can own all calls before the frame hook is reachable.
# Isolate frame execution with a matched runtime switch on all three arms.
# AI-authored by OpenAI GPT-6.3 Astra.
FRAME_ONLY = {"BENDER_NATIVE_S1A": "0"}
RUNTIME = {arm: FRAME_ONLY if arm in AOT_ARMS and arm != "wpo" else {} for arm in ARMS}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def artifact(path):
    data = path.read_bytes()
    return {"file": path.name, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def selection(directory, log, arm):
    generated = (directory / "native.c").read_text()
    manifest = (directory / "native-executors.txt").read_text()
    ids = re.findall(rf"^(\d+) {HOT}$", manifest, re.M)
    require(len(ids) == 1, f"{directory}: expected one executor for {HOT}, got {ids}")
    ident, = ids
    _, _, captures, physical = AOT_ARMS[arm]

    adapters = re.findall(rf"^static int nx_machine_{ident}\([^\n]+\) \{{\n(.*?)^\}}",
                          generated, re.M | re.S)
    guard_count = sum(body.count(CAPTURE_GUARD) for body in adapters)
    require(bool(guard_count) == bool(captures), f"{directory}: unexpected {HOT} capture guard count")
    require(captures or CAPTURE_GUARD not in generated, f"{directory}: capture marker in control")

    frames = re.findall(rf"^wpo-machine-frame {ident} {HOT} .+$", log, re.M)
    recoveries = re.findall(rf"^wpo-machine-recovery {ident} {HOT} slots=\d+$", log, re.M)
    require(len(frames) == len(recoveries) == int(bool(adapters)),
            f"{directory}: inconsistent {HOT} machine and recovery emission")
    selected = re.findall(rf"^wpo-machine-arm64 {ident} {HOT} frame=\d+$", log, re.M)
    raw_label = f"Lnx_arm64_{ident}_raw"
    labels = generated.count(raw_label + r":\n")
    require(len(selected) == labels <= physical, f"{directory}: inconsistent {HOT} ARM64 emission")
    require(physical or "wpo-machine-arm64 " not in log, f"{directory}: ARM64 selection in control")

    words = re.findall(rf"^static const uint32_t nx_{ident}_words\[\] = \{{([\d,]+)\}};$",
                       generated, re.M)
    require(len(words) == 1, f"{directory}: missing or ambiguous {HOT} bytecode")
    word_list = words[0].split(",")
    return dict(executor_id=ident, entry_word=int(word_list[0]), word_count=len(word_list),
                capture_guards=guard_count, machine_frame=frames, recovery=recoveries,
                arm64_requested=bool(physical), arm64_emitted=bool(labels), arm64_selection=selected)


def probe_counts(path, plan, expect_hit, forced):
    sidecar = path.with_name(path.name + ".sites.json")
    data = json.loads(sidecar.read_text())
    require(data["schema"] == 1 and data["dropped"] == data["truncated"] == 0 and data["sites"],
            f"{sidecar}: missing or incomplete work-site telemetry")
    hot = []
    total = 0
    for row in data["sites"]:
        hits, misses = row["machine_hits"], row["machine_misses"]
        require(all(type(n) is int and n >= 0 for n in (hits, misses)),
                f"{sidecar}: invalid machine counts: {row}")
        total += hits
        if row["name"] == HOT and (hits or misses):
            require(row["source"] == str(SOURCE) and row["pc"] == 0
                    and row["word"] == plan["entry_word"] and row["words"] == plan["word_count"],
                    f"{sidecar}: machine event does not match the original {HOT} entry: {row}")
            hot.append(row)
    require(len(hot) <= 1, f"{sidecar}: ambiguous {HOT} entry")
    hits = sum(row["machine_hits"] for row in hot)
    require(bool(hits) == expect_hit, f"{sidecar}: unexpected {HOT} machine_hits={hits}")
    require(not forced or total == 0, f"{sidecar}: forced deopt recorded {total} machine hits")
    return dict(work_profile=artifact(path), sites=artifact(sidecar), entry_sites=hot,
                mandel_iter_machine_hits=hits, all_machine_hits=total)


def measure(out, verify_only):
    cc = shutil.which(os.environ.get("CC", "clang"))
    require(cc, "set CC to a Clang executable")
    out.mkdir(parents=True, exist_ok=True)
    require(not any(out.iterdir()), f"--out must be empty: {out}")
    settings = dict(CC=str(Path(cc).absolute()), LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
                    BENDER_NUM_THREADS="1", BENDER_LANES="0", BENDER_TIMESLICE="0",
                    BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(out / "cache"))
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(settings)

    def run(argv, flags=None, log=None):
        child_env = env if flags is None else {**env, **flags}
        proc = subprocess.run(argv, cwd=out, env=child_env, stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=300)
        if log is not None:
            log.write_bytes(proc.stdout + b"\n" + proc.stderr)
        require(proc.returncode == 0,
                f"{argv}: exit {proc.returncode}: {proc.stderr[-3000:].decode(errors='replace')}")
        return proc.stdout

    revision = run(["git", "-C", ROOT, "rev-parse", "HEAD"]).decode().strip()
    version = run([BENDER, "-v"]).decode().strip()
    require(revision[:9] in version, f"built Bender {version!r} does not match {revision}")
    cc_version = run([settings["CC"], "--version"]).decode().strip()
    require("clang" in cc_version.lower(), f"machine frames require Clang, got {cc_version}")
    target = run([settings["CC"], "-dumpmachine"]).decode().strip()
    arm64_target = target.split("-", 1)[0] in ("arm64", "aarch64")
    report = dict(
        schema=1, status="qualifying", authorship="AI-authored by OpenAI GPT-6.2 Sol Fast",
        scope="Unscored fresh-process comparison on canonical Mandelbrot; no training",
        metric="Wall milliseconds including process startup and PBM capture; lower is faster",
        revision=revision, platform=platform.platform(), logical_cpus=os.cpu_count(),
        compiler={**artifact(BENDER), "version": version},
        cc=dict(version=cc_version, target=target), env=settings, forced_env=FORCED,
        verify_only=verify_only, arms=ARMS, runtime=RUNTIME, sources={
            str(p.relative_to(ROOT)): artifact(p) for p in (SOURCE, C_SOURCE, FIXTURE)
        }, builds={}, inputs={},
    )

    def save():
        pending = out / "results.tmp"
        pending.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
        pending.replace(out / "results.json")

    oracles = {size: pbm_reference(size) for size in SIZES}
    check_pbm(200, oracles[200], FIXTURE.read_bytes(), "independent reference vs Game fixture")
    for size, expected in oracles.items():
        path = out / f"oracle-{size}.pbm"
        path.write_bytes(expected)
        report["inputs"][size] = dict(oracle=artifact(path), checks={}, probes={}, blocks=[])
    save()

    def build(arm, probe=False):
        label = f"probe-{arm}" if probe else arm
        image = out / label
        log = out / f"{label}.log"
        if arm == "c":
            flags = {}
            argv = [settings["CC"], "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off",
                    C_SOURCE, "-o", image]
        else:
            flags = {f"BENDER_WPO_{key}": str(value) for key, value in zip(SWITCHES, AOT_ARMS[arm])}
            flags.update(BENDER_WPO_SITES=str(int(probe)), BENDER_WPO_NOTES="1")
            argv = [BENDER, "build", SOURCE, "--production", "--no-pgo", "--no-jit",
                    "--no-incremental", "-o", image]
        run(argv, flags, log)
        entry = dict(binary=artifact(image), argv=list(map(str, argv)), env=flags, log=artifact(log))
        if arm != "c":
            directory = out / f"{label}-native"
            native = directory / "native.c"
            require(("bender_native_work_event(" in native.read_text()) == probe,
                    f"{native}: incorrect work-site instrumentation")
            plan = selection(directory, log.read_text(errors="replace"), arm)
            entry.update(native_c={**artifact(native), "file": str(native.relative_to(out))},
                         plan=plan, linked_arm64=None)
            if plan["arm64_emitted"] and arm64_target:
                objdump = shutil.which("objdump") or shutil.which("llvm-objdump")
                require(objdump, f"{label}: need objdump to check the emitted ARM64 leaf")
                disassembly = run([objdump, "-d", "--no-show-raw-insn", image])
                disassembly_path = out / f"{label}.disassembly"
                disassembly_path.write_bytes(disassembly)
                entry["disassembly"] = artifact(disassembly_path)
                entry["linked_arm64"] = linked_arm64(disassembly.decode(), {HOT: plan["executor_id"]})
            if probe:
                timed = report["builds"][arm]
                require(plan == timed["plan"] and bool(entry["linked_arm64"]) == bool(timed["linked_arm64"]),
                        f"{arm}: machine selection differs between probe and timed images")
        report["builds"][label] = entry
        save()
        return image

    images = {arm: build(arm) for arm in ARMS}
    probes = {arm: build(arm, probe=True) for arm in AOT_ARMS}
    for size, expected in oracles.items():
        entry = report["inputs"][size]
        for arm, image in images.items():
            stdout = run([image, str(size)], RUNTIME[arm])
            check_pbm(size, stdout, expected, f"{arm}/{size}")
            entry["checks"][arm] = entry["oracle"]["sha256"]
        for arm, image in probes.items():
            plan = report["builds"][image.name]["plan"]
            entry["probes"][arm] = samples = {}
            variants = [("normal", RUNTIME[arm]), ("forced", {**RUNTIME[arm], **FORCED})]
            if plan["capture_guards"]:
                variants.append(("helper-enabled", {}))
            for mode, flags in variants:
                profile = out / f"{image.name}-{size}-{mode}.json"
                stdout = run([image, "--work-profile", profile, str(size)],
                             {**flags, "BENDER_WPO_SITES": "1"})
                check_pbm(size, stdout, expected, f"{image.name}/{size}/{mode}")
                forced = mode == "forced"
                hits = size * size if plan["capture_guards"] and mode == "normal" else 0
                samples[mode] = probe_counts(profile, plan, bool(hits), forced)
                require(samples[mode]["mandel_iter_machine_hits"] == hits,
                        f"{arm} {mode}: expected {hits} machine hits")
                samples[mode]["runtime"] = flags
                samples[mode]["stdout_sha256"] = entry["oracle"]["sha256"]
        save()

    if not verify_only:
        report["status"] = "measuring"
        for size, expected in oracles.items():
            entry = report["inputs"][size]
            for order in orders(ARMS):
                block = dict(order=order, load_before=os.getloadavg(), ms={})
                for arm in order:
                    start = perf_counter_ns()
                    stdout = run([images[arm], str(size)], RUNTIME[arm])
                    ms = (perf_counter_ns() - start) / 1e6
                    check_pbm(size, stdout, expected, f"timed {arm}/{size}")
                    block["ms"][arm] = ms
                block["load_after"] = os.getloadavg()
                block["paired_ratios"] = {f"{a}/{b}": block["ms"][a] / block["ms"][b] for a, b in CONTRASTS}
                entry["blocks"].append(block)
                save()
            entry["median_ms"] = {arm: statistics.median(b["ms"][arm] for b in entry["blocks"])
                                  for arm in ARMS}
            entry["median_paired_ratios"] = {
                ratio: statistics.median(b["paired_ratios"][ratio] for b in entry["blocks"])
                for ratio in entry["blocks"][0]["paired_ratios"]
            }
            print(f"N={size} median wall ms: {entry['median_ms']}", flush=True)
    report["status"] = "complete"
    save()
    physical = report["builds"]["captures-arm64"]
    print(f"{HOT} ARM64 emitted: {physical['plan']['arm64_emitted']}; "
          f"linked physical leaf verified: {bool(physical['linked_arm64'])}")
    print(f"{'Verified both inputs' if verify_only else 'Completed paired comparison'}: {out / 'results.json'}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="empty directory for binaries and receipts")
    parser.add_argument("--verify-only", action="store_true", help="qualify both inputs without timing blocks")
    args = parser.parse_args()
    measure(args.out.resolve(), args.verify_only)


if __name__ == "__main__":
    main()
