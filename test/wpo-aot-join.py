"""AI-authored linked AOT diamond execution checks and paired comparison."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shlex
import shutil
from statistics import median
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-aot-join.ben"
COMPILER = BUILD / "bender"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def census(data):
    sites = {}
    for line in data.decode().splitlines():
        if line.startswith("join-census "):
            _, name, *counts = line.split()
            entries, ops, *pcs = map(int, counts)
            if name in sites or len(pcs) != 18 or min(entries, ops, *pcs) < 0:
                raise ValueError(line)
            yes, no = pcs[4], pcs[10]
            expected = [yes + no] + [yes] * 6 + [no] * 5 + [yes + no] * 5 + [0]
            if pcs != expected or ops != sum(pcs) or entries < yes + no:
                raise ValueError(f"unexpected retirements: {line}")
            sites[name] = dict(entries=entries, native_ops=ops, truthy=yes, falsey=no)
    if set(sites) != {"diamond", "divide-join"}:
        raise ValueError(data)
    return sites


def elapsed(data):
    checksum, duration = data.decode("ascii").strip().split(",")
    value = float(duration)
    if checksum != "200040000" or not math.isfinite(value) or value <= 0:
        raise ValueError(data)
    return value


def qualify(work, measure):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
               BENDER_WPO_AOT_MACHINE="1", BENDER_WPO_PGO="1", BENDER_WPO_INCREMENTAL="0",
               XDG_CACHE_HOME=str(work / "cache"))
    commands = []

    def run(*command, **options):
        commands.append(dict(argv=list(map(str, command)), overrides=options))
        proc = subprocess.run(command, cwd=work, env={**env, **options}, stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=180)
        if proc.returncode:
            raise RuntimeError((command, proc.stdout[-2000:], proc.stderr[-3000:]))
        return proc

    def generate(name, enabled, instrumented, fields=False):
        exe = work / name
        source = SOURCE.with_name("wpo-aot-join-fields.ben") if fields else SOURCE
        result = run(COMPILER, "--aot", source, "--native", "--no-jit", "--no-auto-pgo",
                     *(["--native-telemetry"] if instrumented else []), "-c", "-o", exe,
                     BENDER_WPO_PAIR_JOINS=str(int(enabled)))
        log = result.stdout + result.stderr
        (work / (name + ".log")).write_bytes(log)
        generated = work / (name + "-native")
        labels = ("swap-fields", "project-field") if fields else ("diamond", "divide-join")
        returns = (13, 12) if fields else (17, 17)
        ids = {label: ident for ident, label, pc in re.findall(
            r"^wpo-machine-join (\d+) (\S+) return=(\d+) fields=2 sites=2$", log.decode(), re.M)
            if (label, int(pc)) in zip(labels, returns)}
        if set(ids) != (set(labels) if enabled else set()):
            raise ValueError((name, ids, log[-1500:]))
        native = generated / "native.c"
        code = native.read_text()
        if sorted(re.findall(r"^#define NX_JOIN_FRAME_(\d+) 1$", code, re.M)) != sorted(ids.values()):
            raise ValueError(f"missing or duplicate join bodies in {name}")
        flags = ["-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off", "-UNDEBUG",
                 "-DBENDER_AOT_NATIVE_INIT", "-I", BUILD, "-I", ROOT / "src/include",
                 "-I", ROOT / "src/conf"]
        if instrumented and not measure and not fields:
            frame = work / "frame"
            cc = os.environ.get("CC", "clang")
            # Compile only the runtime with this checkpoint hook. Generated
            # code has no way to see the macro in the other translation unit.
            hooked = work / "hooked.o"
            run(cc, "-O0", "-std=c99", "-DBENDER_NATIVE_EXECUTORS", "-I", BUILD,
                "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
                "-DBENDER_NATIVE_PRIVATE_GATE_HOOK(F,S,P)=((void)0)",
                "-c", BUILD / "c/bender.c", "-o", hooked)
            for runtime in (BUILD / "libbender.a", hooked):
                run(cc, *flags, "-I", generated, "-iquote", ROOT / "src/core",
                    *(["-DEXPECT_GATE_HOOK"] if runtime == hooked else []),
                    f"-DDIVIDE_CODE=nx_{ids['divide-join']}_code", ROOT / "test/c/wpo-aot-join-frame.c",
                    runtime, *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl")),
                    "-o", frame)
                print(run(frame).stdout.decode().strip())
        elif instrumented and fields and not measure:
            frame = work / "field-frame"
            run(os.environ.get("CC", "clang"), *flags, "-I", generated,
                "-iquote", ROOT / "src/core", f"-DPROJECT_CODE=nx_{ids['project-field']}_code",
                ROOT / "test/c/wpo-aot-join-frame.c", BUILD / "libbender.a",
                *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl")), "-o", frame)
            print(run(frame).stdout.decode().strip())
        if instrumented:
            flags.extend(["-I", generated, f"-DJOIN_TAG=nx_{ids[labels[0]]}",
                          f"-DDIVIDE_TAG=nx_{ids[labels[1]]}"])
            if fields:
                flags.append("-DJOIN_FIELDS")
            unit = ROOT / "test/c/wpo-aot-join-census.c"
        else:
            flags.append("-DBENDER_NATIVE_TELEMETRY=0")
            unit = native
        run(os.environ.get("CC", "clang"), *flags, exe.with_suffix(".c"), unit, BUILD / "libbender.a",
            *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl")), "-o", exe)
        return exe

    oracle = run(COMPILER, "--no-jit", SOURCE).stdout
    if not oracle.endswith(b"join parity\n"):
        raise ValueError(oracle)
    probe = generate("probe", True, True)
    evidence = {}
    for label, settings in (
            ("stock", {}), ("scheduled", dict(BENDER_TIMESLICE="1", BENDER_SHARED_STACKS="1")),
            ("forced", dict(BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1"))):
        proc = run(probe, BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1", **settings)
        if proc.stdout != oracle:
            raise ValueError((label, proc.stdout, oracle))
        evidence[label] = rows = census(proc.stderr)
        for name, row in rows.items():
            if row["entries"] != (6 if name == "diamond" else 4):
                raise ValueError((name, label, row))
            if label == "forced":
                if row["native_ops"]:
                    raise ValueError((label, row))
            elif label in ("stock", "scheduled"):
                expected = (3, 2) if name == "diamond" else (1, 2)
                if (row["truthy"], row["falsey"]) != expected:
                    raise ValueError((name, label, row))
    if not measure:
        fields = generate("fields", True, True, fields=True)
        reference = run(COMPILER, "--no-jit", SOURCE.with_name("wpo-aot-join-fields.ben")).stdout
        for forced in (False, True):
            proc = run(fields, **(dict(BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")
                                  if forced else {}))
            # One hit per arm. On forced refusal the VM executes PC 0 and
            # both MKTUPs. The ordinary executor still owns interior moves,
            # loads and some GETs; its operation count includes fused work.
            expected = []
            for label, arm, shared in (("swap-fields", 4, 5), ("project-field", 5, 2)):
                counts = [2] + [1] * (2 * arm - 1) + [2] * shared + [0]
                entries, ops = 2, sum(counts)
                if forced:
                    entries = 6
                    ops, counts = {
                        "swap-fields": (15, [0, 0, 0, 1, 0, 0, 0, 1, 2, 0, 2, 0, 0, 0]),
                        "project-field": (11, [0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 2, 0, 0]),
                    }[label]
                expected.append(["join-census", label, *map(str, [entries, ops, *counts])])
            actual = [s.split() for s in proc.stderr.decode().splitlines() if s.startswith("join-census ")]
            if proc.stdout != reference or reference != b"joined field parity\n" or actual != expected:
                raise ValueError((proc.stdout, actual, expected))
            if not forced:
                # After a PC-0 miss the existing executor may re-enter at
                # interior PCs. Only the join owns RETIRE at either MKTUP.
                misses = run(fields, "miss")
                project, = [s for s in misses.stderr.decode().splitlines()
                            if s.startswith("join-census project-field ")]
                entries, ops, *pcs = map(int, project.split()[2:])
                if (misses.stdout != reference or entries < 4 or ops < 15 or len(pcs) != 13
                        or (pcs[0], pcs[3], pcs[8]) != (2, 1, 1)):
                    raise ValueError((misses.stdout, project))
        stepped = run(probe, "step")
        if (stepped.stdout != run(COMPILER, "--no-jit", SOURCE, "step").stdout
                or stepped.stdout != b"join step parity\n"
                or any(s["native_ops"] for s in census(stepped.stderr).values())):
            raise ValueError(("step", stepped.stdout, stepped.stderr))
        for settings in (dict(BENDER_NATIVE_NO_CONTINUATION="1"), dict(BENDER_NATIVE_FORCE_DEOPT="1")):
            proc = run(probe, **settings)
            if proc.stdout != oracle or (("BENDER_NATIVE_FORCE_DEOPT" in settings) !=
                                         all(not row["native_ops"] for row in census(proc.stderr).values())):
                raise ValueError((settings, proc.stdout, proc.stderr))
    witness = run(probe, "time")
    elapsed(witness.stdout)
    evidence["batch"] = counts = census(witness.stderr)
    total = counts["diamond"]
    if (total["entries"] != 40000 or not 19800 <= total["truthy"] <= 20000 or
            not 19800 <= total["falsey"] <= 20000 or counts["divide-join"]["entries"]):
        raise ValueError(counts)
    print("AOT join execution:", evidence)
    arms = {name: generate(name, enabled, False) for name, enabled in (("off", False), ("on", True))}
    for exe in arms.values():
        if run(exe).stdout != oracle:
            raise ValueError(exe)
    if measure:
        retained = work / SOURCE.relative_to(ROOT)
        retained.parent.mkdir(parents=True)
        shutil.copyfile(SOURCE, retained)
        files = [SOURCE, probe, *arms.values(), *(work / (name + "-native/native.c")
                                                for name in ("probe", *arms))]
        before = {str(path.relative_to(work)) if path != SOURCE else str(path.relative_to(ROOT)):
                  digest(path) for path in files}
        rows = []
        for block in range(12):
            order = ["off", "on"] if not block % 2 else ["on", "off"]
            times = {arm: elapsed(run(arms[arm], "time").stdout) for arm in order}
            rows.append([block, order[0], 20000, 200040000, times["off"], times["on"]])
        if list(before.values()) != [digest(path) for path in files]:
            raise RuntimeError("AOT join build changed during timing")
        with (work / "aot.csv").open("x", newline="") as stream:
            writer = csv.writer(stream, lineterminator="\n")
            writer.writerow(["block", "first", "calls", "checksum", "off_ms", "on_ms"])
            writer.writerows(rows)
        before["aot.csv"] = digest(work / "aot.csv")
        (work / "aot.json").write_text(json.dumps(dict(sha256=before, probes=evidence,
            commands=commands, settings={k: v for k, v in env.items() if k.startswith("BENDER_")}),
            indent=2) + "\n")
        print("AOT join off/on ms:", *(median(r[i] for r in rows) for i in (4, 5)),
              "wins:", sum(r[5] < r[4] for r in rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="new external directory; include timing runs")
    args = parser.parse_args()
    if args.out:
        out = args.out.resolve()
        if out == ROOT or ROOT in out.parents or BUILD != ROOT / "build":
            parser.error("use an external directory and an in-tree build for timing")
        revision = subprocess.check_output(["git", "log", "-1", "--format=%h"], cwd=ROOT, text=True).strip()
        if (subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT) or
                not subprocess.check_output([COMPILER, "-v"], text=True).strip().endswith("-" + revision)):
            parser.error("timings require a clean matching build")
        out.mkdir()
        qualify(out, True)
    else:
        with tempfile.TemporaryDirectory() as directory:
            qualify(Path(directory).resolve(), False)
