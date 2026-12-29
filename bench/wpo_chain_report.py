"""AI-authored offline export of a paired test/wpo-chain-vm.py --bench capture."""
import argparse
import csv
import hashlib
import io
import json
import math
from pathlib import Path, PurePosixPath
import re
import statistics
import struct


BLOCKS = 12
CALLS = 200_000
MODES = ("unregistered", "attached")
WORK_COLUMNS = ["block", "order", "mode", "calls", "bits"]
COMPILE_FLAGS = [
    "-std=c99", "-O2", "-UNDEBUG", "-Wall", "-Wextra", "-Wno-unused-function",
    "-fno-fast-math", "-frounding-math", "-ftrapping-math", "-ffp-contract=off",
    "-Wframe-larger-than=2048", "-Werror",
]


def unique_object(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError(f"duplicate build.json key: {key}")
        obj[key] = value
    return obj


def validate_commands(commands):
    if (not isinstance(commands, list) or len(commands) < 15
            or any(not isinstance(command, list) or not command
                   or any(not isinstance(arg, str) or not arg or "\0" in arg for arg in command)
                   for command in commands)):
        raise ValueError("invalid command receipt")

    generate, _, _, probe, run_probe, timed, run_timed = commands[-11:-4]
    if (len(generate) != 5 or generate[1:3] != ["--no-jit", "test/wpo-chain-vm.ben"]
            or generate[4] != "(* u v)"):
        raise ValueError("missing multiplication chain generation command")
    # Captures come from macOS even when the report runs on Windows.
    cli, source = PurePosixPath(generate[0]), PurePosixPath(generate[3])
    work, build = source.parent, cli.parent
    if (not cli.is_absolute() or cli.name != "bender" or build.name != "build"
            or not source.is_absolute() or source.name != "chain.c"):
        raise ValueError("invalid chain source or runtime command path")
    identity = [
        ["git", "rev-parse", "HEAD"], [str(cli), "-v"],
        ["git", "status", "--porcelain"], ["git", "log", "-1", "--format=%h"],
    ]
    if commands[:4] != identity or commands[-4:] != identity:
        raise ValueError("missing before/after build identity commands")

    # Paths in the receipt describe the original capture location. Verify
    # that both links used the retained source's include directory and the
    # same runtime, even when the retained files have been moved.
    link_args = [
        "-I", str(work), "-I", str(build), "-I", "src/include", "-I", "src/conf",
        "-iquote", "src/core", "bench/wpo_chain_vm.c", str(build / "libbender.a"),
        "-lm", "-ldl", "-lpthread", "-o",
    ]
    suffix = COMPILE_FLAGS + link_args + [str(work / "bench")]
    compiler = timed[:-len(suffix)]
    # Allow compiler launchers (e.g. ccache clang), but require visible,
    # counter-free arguments: extra options or response files are unverified.
    if (not compiler or compiler[-1].startswith(("-", "@"))
            or any(PurePosixPath(arg).name not in {"ccache", "sccache", "distcc", "icecc"} for arg in compiler[:-1])
            or timed[-len(suffix):] != suffix):
        raise ValueError("unexpected timed compile arguments; expected no execution counters")
    if (probe != compiler + COMPILE_FLAGS + ["-DCHAIN_PROBE"] + link_args + [str(work / "probe")]
            or run_probe != [str(work / "probe")] or run_timed != [str(work / "bench")]):
        raise ValueError("probe and timed compile/run commands do not match")


def read_csv(raw, columns, name):
    rows = list(csv.reader(io.StringIO(raw.decode("utf-8"), newline=""), strict=True))
    if (len(rows) != 2 * BLOCKS + 1 or rows[0] != columns
            or any(len(row) != len(columns) for row in rows[1:])):
        raise ValueError(f"invalid {name} layout: expected {BLOCKS} paired blocks and {columns}")
    return rows[1:]


def export(directory, destination):
    receipt = json.loads((directory / "build.json").read_text(encoding="utf-8"),
                         object_pairs_hook=unique_object)
    if not isinstance(receipt, dict) or receipt.keys() != {"revision", "version", "commands", "sha256"}:
        raise ValueError("invalid build.json layout")
    revision, version = receipt["revision"], receipt["version"]
    if (not isinstance(revision, str) or not re.fullmatch(r"[0-9a-f]{40}", revision)
            or not isinstance(version, str)
            or not re.fullmatch(r"\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?-[0-9a-f]{4,40}", version)
            or not revision.startswith(version.rsplit("-", 1)[-1])):
        raise ValueError("inconsistent revision/version")
    validate_commands(receipt["commands"])

    hashes = receipt["sha256"]
    retained = ("chain.c", "probe.csv", "samples.csv")
    if not isinstance(hashes, dict) or any(
        not isinstance(hashes.get(name), str) or not re.fullmatch(r"[0-9a-f]{64}", hashes[name])
        for name in (*retained, "probe", "bench", "check", "bender", "libbender.a", "bender.h")
    ):
        raise ValueError("invalid artifact hashes")
    if hashes["probe"] == hashes["bench"]:
        raise ValueError("expected distinct probe and timed binaries")
    data = {}
    for name in retained:
        raw = (directory / name).read_bytes()
        if hashlib.sha256(raw).hexdigest() != hashes[name]:
            raise ValueError(f"hash mismatch: {name}")
        data[name] = raw

    probes = read_csv(data["probe.csv"], WORK_COLUMNS + ["attempts", "hits"], "probe.csv")
    samples = read_csv(data["samples.csv"], WORK_COLUMNS + ["ms"], "samples.csv")
    # Sum (i + 1/2) * (CALLS - i) for 0 <= i < CALLS, exactly in binary64.
    bits = struct.pack(">d", CALLS * (CALLS + 1) * (2 * CALLS + 1) / 12).hex()
    rows = []
    timings = {mode: [] for mode in MODES}
    for i, (sample, probe) in enumerate(zip(samples, probes)):
        block, position = divmod(i, 2)
        mode = MODES[(block + position) % 2]
        expected = [str(block + 1), str(position + 1), mode, str(CALLS), bits]
        if sample[:5] != expected or probe[:5] != expected:
            raise ValueError(f"unexpected work or checksum: block {block + 1}, order {position + 1}")
        if not all(re.fullmatch(r"[0-9]{1,6}", value) for value in probe[5:]):
            raise ValueError(f"invalid probe counts: block {block + 1}, {mode}")
        attempts, hits = map(int, probe[5:])
        if mode == "attached":
            valid = CALLS * 99 <= hits * 100 and hits <= attempts <= CALLS
        else:
            valid = attempts == hits == 0
        if not valid:
            raise ValueError(f"invalid probe counts: block {block + 1}, {mode}")
        ms = float(sample[5])
        if not 0 < ms < math.inf:
            raise ValueError(f"invalid elapsed time: block {block + 1}, {mode}")
        timings[mode].append(ms)
        rows.append([revision, *sample, attempts, hits])

    with destination.open("x", encoding="utf-8", newline="") as output:
        writer = csv.writer(output, lineterminator="\n")
        writer.writerow(["revision", *WORK_COLUMNS, "elapsed_ms", "probe_attempts", "probe_hits"])
        writer.writerows(rows)

    control, attached = (timings[mode] for mode in MODES)
    for mode, times in timings.items():
        print(f"{mode} median: {statistics.median(times):.6f} ms")
    wins = sum(a < u for u, a in zip(control, attached))
    losses = sum(u < a for u, a in zip(control, attached))
    print(f"Paired wins ({BLOCKS} blocks): attached {wins}, unregistered {losses}, "
          f"ties {BLOCKS - wins - losses}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("destination", type=Path, metavar="new.csv")
    args = parser.parse_args()
    try:
        export(args.directory, args.destination)
    except (OSError, ValueError, csv.Error) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
