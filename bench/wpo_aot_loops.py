"""AI-authored, unscored comparison of linked Stage 1 application loops."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess

from micro.panel.chez import executable as chez


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "bench/aot-loops"
BENDER = ROOT / "build/bender"
KERNELS = ("reduction", "midpoint", "swap")
AOT_ARMS = ("native", "wpo", "machine", "trained")
ARM64_ARMS = ("machine-arm64", "trained-arm64")
PEER_ARMS = ("c", "sbcl", "chez")
TRAINED_ARMS = ("trained", "trained-arm64")


def aot_settings(arm, nan_chain, fast=False, copies=False):
    settings = {"BENDER_WPO_AOT_MACHINE": str(int(arm in ("machine", "trained", *ARM64_ARMS)))}
    if arm in ARM64_ARMS:
        settings["BENDER_WPO_AOT_MACHINE_ARM64"] = "1"
        if fast:
            settings["BENDER_WPO_MACHINE_ARM64_FAST"] = "1"
        if copies:
            settings["BENDER_WPO_MACHINE_COPIES"] = "1"
    if nan_chain and settings["BENDER_WPO_AOT_MACHINE"] == "1":
        settings["BENDER_WPO_MACHINE_NAN_CHAIN"] = "1"
    return settings


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def parse(output, expected=None, timed=False):
    checksums, times = {}, {}
    for line in output.decode("ascii").splitlines():
        kernel, bits, elapsed = line.split(",")
        if kernel in checksums or not re.fullmatch("[0-9a-fA-F]{16}", bits):
            raise ValueError(line)
        checksums[kernel] = bits.lower()
        times[kernel] = float(elapsed)
        if timed and not (math.isfinite(times[kernel]) and times[kernel] > 0):
            raise ValueError(line)
    if set(checksums) != set(KERNELS) or (expected is not None and checksums != expected):
        raise ValueError((checksums, expected))
    return times if timed else checksums


def orders(arms=AOT_ARMS + PEER_ARMS):
    # Odd-size Williams design: all cyclic shifts plus their reverses.
    size = len(arms)
    base = [0]
    for index in range(1, size // 2 + 1):
        base.extend((index, size - index))
    for direction in (1, -1):
        for offset in range(size):
            yield [arms[(offset + index) % size] for index in base[::direction]]


def linked_arm64(disassembly, ids):
    # The raw Lnx_arm64_* labels may not survive Mach-O linking. The linked
    # nx_* executor must call a distinct leaf whose entry sets up the physical
    # poll-view registers, either directly or through its nx_machine_* adapter.
    executors = {f"nx_{ident}" for ident in ids.values()}
    adapters = {f"nx_machine_{ident}" for ident in ids.values()}
    symbols, branches = {}, {}
    symbol = None
    for line in disassembly.splitlines():
        header = re.fullmatch(r"([0-9a-f]+) <_?([^>]+)>:", line.strip())
        if header:
            address, symbol = header.groups()
            symbols[symbol] = int(address, 16)
            continue
        if symbol in executors or symbol in adapters:
            branch = re.match(r"\s*([0-9a-f]+):\s+bl\s+((?:0x)?[0-9a-f]+)\b", line)
            if branch:
                address, target = (int(field, 16) for field in branch.groups())
                branches.setdefault(symbol, {})[address] = target
    # Allow an optional stack prologue and incoming argument moves.
    offsets = range(0, 32, 4)
    entry_addresses = {target + offset for calls in branches.values()
                       for target in calls.values() for offset in offsets}
    instructions = {}
    for ins in re.finditer(r"^[ \t]*([0-9a-f]+):[ \t]+(.+)$", disassembly, re.M):
        address = int(ins[1], 16)
        if address in entry_addresses:
            instructions[address] = re.split(r";|//", ins[2], maxsplit=1)[0].strip()
    setup = r"\bldp x1,x2,\[x0,#(?:0x)?8\];ldr x3,\[x0,#(?:24|0x18)\];mov w4,wzr\b"
    evidence = {}
    for kernel, ident in ids.items():
        executor = f"nx_{ident}"
        adapter = f"nx_machine_{ident}"
        executor_calls = branches.get(executor, {})
        callers = [executor]
        if symbols.get(adapter) in executor_calls.values():
            callers.append(adapter)
        candidates = {}
        for caller in callers:
            for call, target in branches.get(caller, {}).items():
                entry = [instructions.get(target + offset, "") for offset in offsets]
                normalized = ";".join(re.sub(r"\s+", " ", ins).replace(", ", ",") for ins in entry)
                if re.search(setup, normalized):
                    candidates[call] = (caller, target, entry)
        if len(candidates) != 1:
            raise RuntimeError((kernel, executor, "expected one linked physical call", candidates))
        call, (caller, target, entry) = next(iter(candidates.items()))
        evidence[kernel] = dict(executor=executor, caller=caller, call=hex(call),
                                target=hex(target), entry=entry)
    if len({row["target"] for row in evidence.values()}) != len(ids):
        raise RuntimeError(("shared physical call targets", evidence))
    return evidence


def measure(out, calls, verify_only, *, arm64=False, nan_chain=False, fast=False, copies=False):
    aot_arms = AOT_ARMS + (ARM64_ARMS if arm64 else ())
    arms = aot_arms + PEER_ARMS
    objdump = None
    if arm64:
        if platform.machine() not in ("arm64", "aarch64") or platform.system() not in ("Darwin", "Linux"):
            raise SystemExit("--arm64 requires an AArch64 macOS/Linux host")
        objdump = shutil.which("objdump") or shutil.which("llvm-objdump")
        if not objdump:
            raise SystemExit("--arm64 requires an AArch64-capable objdump")
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_JIT="off", BENDER_TIMESLICE="0", BENDER_NUM_THREADS="1",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_AUTO_PGO_MIN_CALLS="1")

    def run(argv, **options):
        p = subprocess.run(argv, cwd=out, stdin=subprocess.DEVNULL, capture_output=True,
                           timeout=300, env={**env, **options})
        if p.returncode:
            raise RuntimeError((argv, p.stdout, p.stderr))
        return p

    report = dict(revision=run(["git", "-C", ROOT, "rev-parse", "HEAD"]).stdout.decode().strip(),
                  platform=platform.platform(), cpus=os.cpu_count(), compiler=digest(BENDER),
                  n=20000, calls=calls, warmup=64, train_n=500, train_calls=64,
                  options=dict(arm64=arm64, nan_chain=nan_chain, verify_only=verify_only,
                               fast=fast, copies=copies), arms=arms,
                  builds={}, probes={}, blocks=[])
    args = [str(report["n"]), str(calls)]
    train = ["500", "64"]
    ben = SOURCE / "loops.ben"
    vm = [BENDER, "--no-jit", ben]
    quiet = dict(BENDER_NO_PROFILE="1")
    oracle = parse(run(vm + args, **quiet).stdout)
    report["checksum"] = oracle
    commands = {}

    def build(arm, probe, cold=False):
        settings = aot_settings(arm, nan_chain, fast, copies)
        machine = settings["BENDER_WPO_AOT_MACHINE"] == "1"
        physical = arm in ARM64_ARMS
        uses_profile = arm in TRAINED_ARMS
        trained = uses_profile and not cold
        flags = ["--no-wpo"] if arm == "native" else ["--production"]
        if not uses_profile:
            flags.append("--no-pgo")
        prefix = "probe-" if probe else ""
        exe = out / (prefix + arm)
        settings.update(BENDER_WPO_SITES=str(int(probe)),
                        XDG_CACHE_HOME=str(out / (prefix + arm + "-cache")))
        p = run([BENDER, "build", ben, "--no-jit", "--no-incremental", *flags, "-o", exe],
                 **settings)
        log = p.stdout + p.stderr
        label = arm.replace("trained", "cold") if cold else arm
        (out / (prefix + label + ".log")).write_bytes(log)
        rows = re.findall(rb"^wpo-machine-frame (\d+) (\S+) .* weighted=(\d+)$", log, re.M)
        ids = {kernel.decode(): ident.decode() for ident, kernel, _ in rows}
        weights = {kernel.decode(): int(weight) for _, kernel, weight in rows}
        if len(rows) != len(ids) or set(ids) != (set(KERNELS) if machine else set()):
            raise RuntimeError((label, weights))
        if any((v > 0) != trained for v in weights.values()):
            raise RuntimeError((label, weights))
        code = out / (prefix + arm + "-native/native.c")
        generated = code.read_bytes()
        selected = re.findall(rb"^wpo-machine-arm64 (\d+) (\S+) frame=\d+$", log, re.M)
        expected_selection = sorted((ident.encode(), name.encode()) for name, ident in ids.items()) if physical else []
        expected_labels = sorted(ident for ident, _ in expected_selection)
        labels = re.findall(rb'Lnx_arm64_(\d+)_raw:\\n', generated)
        if sorted(selected) != expected_selection or sorted(labels) != expected_labels:
            raise RuntimeError((label, "physical selection", selected, labels, expected_selection))
        receipt = dict(binary=digest(exe), generated=digest(code),
                       weighted_sites=weights, bytes=exe.stat().st_size)
        if physical:
            disassembly = run([objdump, "-d", "--no-show-raw-insn", exe]).stdout.decode()
            receipt["linked_arm64"] = linked_arm64(disassembly, ids)
        report["builds"][prefix + label] = receipt
        if cold:
            expected = run(vm + train, **quiet).stdout
            actual = run([exe, *train], BENDER_WPO_TRAIN_VM="1", **settings).stdout
            if actual != expected:
                raise RuntimeError("training parity")
            return
        if not probe:
            if weights != report["builds"]["probe-" + arm]["weighted_sites"]:
                raise RuntimeError("profile plan differs between probe and timed build")
            if b"bender_native_work_event(" in generated:
                raise RuntimeError("site instrumentation in timed build")
            commands[arm] = [exe, *args, "time"]
            parse(run([exe, *args], **quiet).stdout, oracle)
            parse(run([exe, *args], BENDER_NATIVE_FORCE_DEOPT="1",
                      BENDER_NATIVE_NO_CONTINUATION="1", **quiet).stdout, oracle)
            return
        path = out / (arm + ".json")
        parse(run([exe, "--work-profile", path, *args], BENDER_WPO_SITES="1", **quiet).stdout, oracle)
        sites = json.loads(Path(str(path) + ".sites.json").read_text())
        if sites["dropped"] or sites["truncated"]:
            raise RuntimeError("incomplete site probe")
        expected_hits = {(kernel, 0): calls + report["warmup"] for kernel in KERNELS} if machine else {}
        hits = {}
        for row in sites["sites"]:
            if row["machine_misses"]:
                raise RuntimeError((arm, "machine miss", row))
            if row["machine_hits"]:
                site = (row["name"], row["pc"])
                hits[site] = hits.get(site, 0) + row["machine_hits"]
        if hits != expected_hits:
            raise RuntimeError((arm, hits, expected_hits))
        report["probes"][arm] = {kernel: hits.get((kernel, 0), 0) for kernel in KERNELS}
        parse(run([exe, *args], BENDER_NATIVE_FORCE_DEOPT="1",
                  BENDER_NATIVE_NO_CONTINUATION="1", **quiet).stdout, oracle)

    for probe in (True, False):
        for arm in aot_arms:
            if arm in TRAINED_ARMS:
                build(arm, probe, cold=True)
            build(arm, probe)
    cc = shutil.which("clang")
    run([cc, "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off", SOURCE / "loops.c", "-o", out / "c"])
    sbcl = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit"]
    fasl = out / "loops.fasl"
    run([*sbcl, "--non-interactive", "--eval",
         f'(compile-file {json.dumps(str(SOURCE / "loops.lisp"))} :output-file {json.dumps(str(fasl))})'])
    compile_ss = out / "compile.ss"
    compile_ss.write_text("(import (chezscheme))\n(parameterize ([optimize-level 3])"
                          " (apply compile-file (cdr (command-line))))\n")
    run([chez(), "--script", compile_ss, SOURCE / "loops.ss", out / "loops.so"])
    commands.update(c=[out / "c", *args],
                    sbcl=[*sbcl, "--script", fasl, *args],
                    chez=[chez(), "--script", out / "loops.so", *args])
    for arm in PEER_ARMS:
        parse(run(commands[arm], **quiet).stdout, oracle)
    results = out / "results.json"
    if verify_only:
        results.write_text(json.dumps(report, indent=2) + "\n")
        print("Verified all checksums, profile uses and machine hits:", report["probes"])
        return
    for order in orders(arms):
        block = {"order": order, "ms": {}, "load_before": os.getloadavg()}
        for arm in order:
            block["ms"][arm] = parse(run(commands[arm], **quiet).stdout, oracle, timed=True)
        block["load_after"] = os.getloadavg()
        report["blocks"].append(block)
        results.write_text(json.dumps(report, indent=2) + "\n")
    report["median_ms"] = {k: {a: statistics.median(b["ms"][a][k] for b in report["blocks"])
                                for a in arms} for k in KERNELS}
    print(json.dumps(report["median_ms"], indent=2))
    results.write_text(json.dumps(report, indent=2) + "\n")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--verify-only", action="store_true", help="check checksums and hits without timing blocks")
    parser.add_argument("--arm64", action="store_true", help="add untrained and trained physical AArch64 AOT arms")
    parser.add_argument("--nan-chain", action="store_true", help="enable NaN chaining for all machine arms")
    parser.add_argument("--fast", action="store_true", help="select compact AArch64 guards and branches")
    parser.add_argument("--copies", action="store_true", help="propagate raw copies before AArch64 allocation")
    opt = parser.parse_args(argv)
    if (opt.fast or opt.copies) and not opt.arm64:
        parser.error("--fast and --copies require --arm64")
    measure(opt.out.resolve(), 64 if opt.verify_only else 512, opt.verify_only,
            arm64=opt.arm64, nan_chain=opt.nan_chain, fast=opt.fast, copies=opt.copies)


if __name__ == "__main__":
    main()
