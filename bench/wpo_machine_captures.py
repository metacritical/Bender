"""Compare guarded machine captures on the unchanged Game Mandelbrot sources.

AI-authored by OpenAI GPT-6.2 Sol Fast. Requires Python 3, Clang, and a
native-executor build on macOS/Linux. AArch64 builds that emit the physical
leaf also require an AArch64-capable objdump.

    make CC=clang NATIVE_EXECUTORS=1 bench-wpo-machine-captures ARGS="--out NEW_DIR"

Add --verify-only inside ARGS to qualify both inputs without collecting timings.
Ordinary WPO keeps the direct helper. The three frame arms share the same
runtime inliner exclusion; a separate probe checks normal helper priority.
Add --arm64-registers inside ARGS on AArch64 to compare the physical leaf,
argument registers, and argument registers with fast instructions and NaN
guard coalescing. This panel requires a linked physical leaf for all three.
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
from wpo_arm64_linked import verify_leaf_metrics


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
ARM64_BASE = "captures-arm64"
ARM64_REGISTERS = "captures-arm64-registers"
ARM64_FAST = "captures-arm64-registers-fast"
ARM64_REGISTER_ARMS = (ARM64_BASE, ARM64_REGISTERS, ARM64_FAST)
ARM64_REGISTER_AOT_ARMS = {
    "wpo": AOT_ARMS["wpo"],
    **dict.fromkeys(ARM64_REGISTER_ARMS, AOT_ARMS[ARM64_BASE]),
}
ARM64_REGISTER_CONTRASTS = (
    (ARM64_BASE, "wpo"),
    (ARM64_REGISTERS, ARM64_BASE),
    (ARM64_FAST, ARM64_REGISTERS),
    *((arm, "c") for arm in ARM64_REGISTER_ARMS),
)
ARM64_LEAF_FIELDS = ("frame_bytes", "stack_loads", "stack_stores", "arithmetic_guards")
FORCED = {"BENDER_NATIVE_FORCE_DEOPT": "1"}
# The inline helper can own all calls before the frame hook is reachable.
# Isolate frame execution with a matched runtime switch on all three arms.
# AI-authored by OpenAI GPT-6.3 Astra.
FRAME_ONLY = {"BENDER_NATIVE_S1A": "0"}
RUNTIME = {arm: FRAME_ONLY if arm in AOT_ARMS and arm != "wpo" else {} for arm in ARMS}


def panel_settings(arm64_registers):
    if not arm64_registers:
        return AOT_ARMS, ARMS, CONTRASTS, RUNTIME
    arms = (*ARM64_REGISTER_AOT_ARMS, "c")
    runtime = {arm: FRAME_ONLY if arm in ARM64_REGISTER_ARMS else {} for arm in arms}
    return ARM64_REGISTER_AOT_ARMS, arms, ARM64_REGISTER_CONTRASTS, runtime


def build_flags(arm, settings, probe):
    flags = {f"BENDER_WPO_{key}": str(value) for key, value in zip(SWITCHES, settings)}
    flags.update(BENDER_WPO_SITES=str(int(probe)), BENDER_WPO_NOTES="1")
    if arm in (ARM64_REGISTERS, ARM64_FAST):
        flags["BENDER_WPO_ARM64_ARG_REGS"] = "1"
    if arm == ARM64_FAST:
        flags.update(BENDER_WPO_MACHINE_ARM64_FAST="1", BENDER_WPO_MACHINE_NAN_CHAIN="1")
    return flags


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def artifact(path):
    data = path.read_bytes()
    return {"file": path.name, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def arm64_leaf_stats(generated, raw_label, frame_bytes, directory):
    _, start, assembly = generated.partition(f'    "{raw_label}:\\n"\n')
    quoted, end, _ = assembly.partition('    ".cfi_endproc\\n"\n')
    require(start and end, f"{directory}: missing generated ARM64 leaf body")
    body = "".join(json.loads(line.strip()) for line in quoted.splitlines())
    frame_init = f"\tmovz x17, #{frame_bytes}\n\tsub sp, sp, x17\n"
    frame_exit = f"\tmovz x17, #{frame_bytes}\n\tadd sp, sp, x17\n"
    require(body.startswith(".cfi_startproc\n") and body.endswith("\tret\n")
            and not re.search(r"^\t(?:bl|blr) ", body, re.M),
            f"{directory}: invalid generated ARM64 leaf")
    require(0 <= frame_bytes <= 4096 and frame_bytes % 16 == 0
            and body.count("\tsub sp,") == body.count("\tadd sp,") == int(bool(frame_bytes))
            and (not frame_bytes or (frame_init in body and frame_exit in body)),
            f"{directory}: generated ARM64 frame does not match frame={frame_bytes}")

    # Count static memory instructions addressed through SP (including pair
    # instructions as one each). The arithmetic guards are the result NaN
    # checks and divisor-zero checks, excluding input and poll guards.
    stack = r"^\t(?:{ops}) [^\n]*\[sp(?:,|\])[^\n]*$"
    miss = f"{raw_label}_miss"
    arithmetic = r"\tf(?:add|sub|mul|div) (d\d+), [^\n]+\n"
    slow_nan = (r"\tfmov x16, \1\n\tand x17, x16, #0x7fffffffffffffff\n"
                rf"\tmovz x8, #0x7ff0, lsl #48\n\tcmp x17, x8\n\tb\.ls 1f\n\tb {miss}\n")
    fast_nan = rf"\tfcmp \1, \1\n(?:\tb\.vs {miss}|\tb\.vc 1f\n\tb {miss})\n"
    divide = (rf"(?:\tfmov x16, (d\d+)\n\tlsl x16, x16, #1\n\tcbnz x16, 1f\n\tb {miss}\n1:\n"
              rf"\tfdiv d\d+, d\d+, \1\n|\tfcmp (d\d+), #0\.0\n"
              rf"(?:\tb\.eq {miss}\n|\tb\.ne 1f\n\tb {miss}\n1:\n)\tfdiv d\d+, d\d+, \2\n)")
    return dict(
        frame_bytes=frame_bytes,
        stack_loads=len(re.findall(stack.format(ops="ldr|ldp"), body, re.M)),
        stack_stores=len(re.findall(stack.format(ops="str|stp"), body, re.M)),
        arithmetic_guards=len(re.findall(arithmetic + f"(?:{slow_nan}|{fast_nan})", body))
        + len(re.findall(divide, body)),
    )


def linked_capture_arm64(disassembly, plan, label):
    proof = linked_arm64(disassembly, {HOT: plan["executor_id"]})
    if "arm64_leaf" in plan:
        verify_leaf_metrics(disassembly, proof[HOT]["target"], plan["arm64_leaf"], label)
    return proof


def selection(directory, log, arm, *, arm64_registers=False):
    generated = (directory / "native.c").read_text()
    manifest = (directory / "native-executors.txt").read_text()
    ids = re.findall(rf"^(\d+) {HOT}$", manifest, re.M)
    require(len(ids) == 1, f"{directory}: expected one executor for {HOT}, got {ids}")
    ident, = ids
    aot_arms = ARM64_REGISTER_AOT_ARMS if arm64_registers else AOT_ARMS
    _, _, captures, physical = aot_arms[arm]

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
    plan = dict(executor_id=ident, entry_word=int(word_list[0]), word_count=len(word_list),
                capture_guards=guard_count, machine_frame=frames, recovery=recoveries,
                arm64_requested=bool(physical), arm64_emitted=bool(labels), arm64_selection=selected)
    if arm64_registers:
        require(len(frames) == int(bool(captures)), f"{directory}: unexpected {HOT} frame selection")
        all_selections = re.findall(r"^wpo-machine-arm64 .+$", log, re.M)
        all_labels = re.findall(r'Lnx_arm64_\d+_raw:\\n', generated)
        require(all_selections == selected and len(selected) == len(all_labels) == physical,
                f"{directory}: expected {physical} generated ARM64 leaf for {HOT}")
        if physical:
            frame_bytes = int(selected[0].split("frame=")[1])
            plan["arm64_leaf"] = arm64_leaf_stats(generated, raw_label, frame_bytes, directory)
    return plan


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


def measure(out, verify_only, *, arm64_registers=False):
    aot_arms, arms, contrasts, runtime = panel_settings(arm64_registers)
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
    require(not arm64_registers or arm64_target, "--arm64-registers requires an AArch64 Clang target")
    report = dict(
        schema=1, status="qualifying", authorship="AI-authored by OpenAI GPT-6.2 Sol Fast",
        scope="Unscored fresh-process comparison on canonical Mandelbrot; no training",
        metric="Wall milliseconds including process startup and PBM capture; lower is faster",
        revision=revision, platform=platform.platform(), logical_cpus=os.cpu_count(),
        compiler={**artifact(BENDER), "version": version},
        cc=dict(version=cc_version, target=target), env=settings, forced_env=FORCED,
        verify_only=verify_only, arms=arms, runtime=runtime, sources={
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
            flags = build_flags(arm, aot_arms[arm], probe)
            argv = [BENDER, "build", SOURCE, "--production", "--no-pgo", "--no-jit",
                    "--no-incremental", "-o", image]
        run(argv, flags, log)
        entry = dict(binary=artifact(image), argv=list(map(str, argv)), env=flags, log=artifact(log))
        if arm != "c":
            directory = out / f"{label}-native"
            native = directory / "native.c"
            require(("bender_native_work_event(" in native.read_text()) == probe,
                    f"{native}: incorrect work-site instrumentation")
            plan = selection(directory, log.read_text(errors="replace"), arm,
                             arm64_registers=arm64_registers)
            entry.update(native_c={**artifact(native), "file": str(native.relative_to(out))},
                         plan=plan, linked_arm64=None)
            if plan["arm64_emitted"] and arm64_target:
                objdump = shutil.which("objdump") or shutil.which("llvm-objdump")
                require(objdump, f"{label}: need objdump to check the emitted ARM64 leaf")
                disassembly = run([objdump, "-d", "--no-show-raw-insn", image])
                disassembly_path = out / f"{label}.disassembly"
                disassembly_path.write_bytes(disassembly)
                entry["disassembly"] = artifact(disassembly_path)
                entry["linked_arm64"] = linked_capture_arm64(disassembly.decode(), plan, label)
            if probe:
                timed = report["builds"][arm]
                require(plan == timed["plan"] and bool(entry["linked_arm64"]) == bool(timed["linked_arm64"]),
                        f"{arm}: machine selection differs between probe and timed images")
        report["builds"][label] = entry
        save()
        return image

    images = {arm: build(arm) for arm in arms}
    probes = {arm: build(arm, probe=True) for arm in aot_arms}
    for size, expected in oracles.items():
        entry = report["inputs"][size]
        for arm, image in images.items():
            stdout = run([image, str(size)], runtime[arm])
            check_pbm(size, stdout, expected, f"{arm}/{size}")
            entry["checks"][arm] = entry["oracle"]["sha256"]
        for arm, image in probes.items():
            plan = report["builds"][image.name]["plan"]
            entry["probes"][arm] = samples = {}
            variants = [("normal", runtime[arm]), ("forced", {**runtime[arm], **FORCED})]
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
                if arm64_registers:
                    require(samples[mode]["all_machine_hits"] == hits,
                            f"{arm} {mode}: unexpected machine hits outside {HOT}")
                samples[mode]["runtime"] = flags
                samples[mode]["stdout_sha256"] = entry["oracle"]["sha256"]
        save()

    if not verify_only:
        report["status"] = "measuring"
        for size, expected in oracles.items():
            entry = report["inputs"][size]
            for order in orders(arms):
                block = dict(order=order, load_before=os.getloadavg(), ms={})
                for arm in order:
                    start = perf_counter_ns()
                    stdout = run([images[arm], str(size)], runtime[arm])
                    ms = (perf_counter_ns() - start) / 1e6
                    check_pbm(size, stdout, expected, f"timed {arm}/{size}")
                    block["ms"][arm] = ms
                block["load_after"] = os.getloadavg()
                block["paired_ratios"] = {f"{a}/{b}": block["ms"][a] / block["ms"][b] for a, b in contrasts}
                entry["blocks"].append(block)
                save()
            entry["median_ms"] = {arm: statistics.median(b["ms"][arm] for b in entry["blocks"])
                                   for arm in arms}
            entry["median_paired_ratios"] = {
                ratio: statistics.median(b["paired_ratios"][ratio] for b in entry["blocks"])
                for ratio in entry["blocks"][0]["paired_ratios"]
            }
            print(f"N={size} median wall ms: {entry['median_ms']}", flush=True)
    report["status"] = "complete"
    save()
    if arm64_registers:
        for arm in ARM64_REGISTER_ARMS:
            print(f"{arm}: linked {HOT} physical leaf verified; {report['builds'][arm]['plan']['arm64_leaf']}")
    else:
        physical = report["builds"][ARM64_BASE]
        print(f"{HOT} ARM64 emitted: {physical['plan']['arm64_emitted']}; "
              f"linked physical leaf verified: {bool(physical['linked_arm64'])}")
    print(f"{'Verified both inputs' if verify_only else 'Completed paired comparison'}: {out / 'results.json'}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="empty directory for binaries and receipts")
    parser.add_argument("--verify-only", action="store_true", help="qualify both inputs without timing blocks")
    parser.add_argument("--arm64-registers", action="store_true",
                        help="compare three linked AArch64 physical leaves with ordinary WPO and C")
    args = parser.parse_args()
    measure(args.out.resolve(), args.verify_only, arm64_registers=args.arm64_registers)


if __name__ == "__main__":
    main()
