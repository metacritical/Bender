"""AI-authored harness for the packed-feature-batch VM comparison."""

import argparse
import hashlib
import itertools
import json
import os
import platform
import re
import statistics
import struct
import subprocess
import tempfile
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
PHASES = ("generate", "prepare", "compute", "consume", "from_records", "end_to_end")
ARMS = ("records", "packed", "direct")


def fingerprint(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def oracle(n, passes):
    """Independent full-result wire image; update in integer quarter-units."""
    out = bytearray()
    text_bytes = 0
    for i in range(n):
        quarters = (i * 47) % 257 - 128
        gain = (i * 7) % 17
        for p in range(passes):
            quarters += (gain - 8) * 4 + (38 if p % 2 == 0 else -38)
            quarters = min(64, max(-64, quarters))
        text = b""
        if i % 11:
            text = (b"\xc2\xb5\0" if i % 5 == 0 else b"f:") + str(i).encode()
            text += (b"", b"/x", b"/long")[i % 3]
        text_bytes += len(text)
        out.extend(struct.pack("<dBI", quarters / 4, gain, len(text)))
        out.extend(text)
    return out, text_bytes


def environment():
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_LANES="0", BENDER_JIT="off", LC_ALL="C")
    return env


def sample(vm, arm, n, passes, expected, memory=False):
    env = environment()
    with tempfile.TemporaryDirectory() as tmp:
        output = Path(tmp) / "output"
        counters = Path(tmp) / "counts"
        cmd = [str(vm), "-R", str(HERE / "batch.ben"), arm, str(n), str(passes), str(output)]
        if memory:
            env.update(BENDER_ALLOC_COUNT="1", BENDER_ALLOC_COUNT_OUT=str(counters))
            if platform.system() == "Darwin":
                cmd = ["/usr/bin/time", "-l", *cmd]
            elif platform.system() == "Linux" and Path("/usr/bin/time").is_file():
                cmd = ["/usr/bin/time", "-f", "rss_kib=%M", *cmd]
        result = subprocess.run(cmd, capture_output=True, text=True, env=env)
        if result.returncode:
            raise RuntimeError(f"{arm}: {result.stderr}")
        if output.read_bytes() != expected:
            raise ValueError(f"{arm}: full result differs from independent oracle")
        times = [float(t) for t in result.stdout.splitlines()]
        if len(times) != len(PHASES) or not all(t >= 0 for t in times):
            raise ValueError(f"{arm}: invalid phase timings {times}")
        if not memory:
            values = dict(zip(PHASES, times))
            if arm == "direct":
                values["from_records"] = None
            return values
        rss = re.search(r"(\d+)  maximum resident set size", result.stderr)
        kib = re.search(r"rss_kib=(\d+)", result.stderr)
        counts = None
        if counters.exists():
            births = re.findall(r"alloc-count gc=(\d+) buffers=(\d+) bytes=(\d+)",
                                counters.read_text())
            if not births:
                raise ValueError("unrecognized allocation diagnostic")
            counts = dict(zip(("gc_births", "buffer_births", "gc_birth_bytes"),
                              map(sum, zip(*(map(int, b) for b in births)))))
        return {
            "peak_process_rss_bytes": (int(rss[1]) if rss else int(kib[1]) * 1024 if kib else None),
            "whole_process_alloc_counts_if_instrumented": counts,
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--rows", type=int, default=32000)
    parser.add_argument("--passes", type=int, default=12)
    parser.add_argument("--pairs", type=int, default=6)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if not 0 <= args.rows <= 1000000 or args.passes < 0 or args.pairs < 1:
        parser.error("require 0..1000000 rows, nonnegative passes and positive pairs")
    vm = args.bender.resolve()
    vm_hash = fingerprint(vm)
    expected, text_bytes = oracle(args.rows, args.passes)
    trials = []
    orders = tuple(itertools.permutations(ARMS))
    for pair in range(args.pairs):
        order = orders[pair % len(orders)]
        trials.append({arm: sample(vm, arm, args.rows, args.passes, expected) for arm in order})
    memory = {a: sample(vm, a, args.rows, args.passes, expected, memory=True) for a in ARMS}
    cpu = platform.processor()
    if platform.system() == "Darwin":
        cpu = subprocess.check_output(["sysctl", "-n", "machdep.cpu.brand_string"], text=True).strip()
    version = subprocess.check_output([str(vm), "-v"], env=environment(), text=True).strip()
    if vm_hash != fingerprint(vm):
        raise RuntimeError("VM binary changed during measurement")
    receipt = {
        "authorship": "AI-authored benchmark and experiment",
        "execution": "source on bytecode VM; BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_JIT=off",
        "vm_version": version, "vm_sha256": vm_hash,
        "batch_sha256": fingerprint(HERE / "batch.ben"),
        "clip_sha256": fingerprint(HERE / "clip.ben"),
        "runner_sha256": fingerprint(Path(__file__)),
        "host": [platform.system(), platform.release(), platform.machine(), cpu],
        "rows": args.rows, "passes": args.passes, "pairs": args.pairs,
        "order": "fresh processes, sequential, cycle through all six permutations of records, packed, direct",
        "wire_validation": "every byte of every timed and diagnostic output equals Python oracle",
        "wire_bytes": len(expected), "wire_sha256": hashlib.sha256(expected).hexdigest(),
        "logical_bytes": {"label_content": text_bytes, "packed_columns": 17 * args.rows + text_bytes},
        "raw_seconds": trials,
        "median_seconds": {a: {k: (None if trials[0][a][k] is None else statistics.median(t[a][k] for t in trials)) for k in PHASES}
                           for a in ARMS},
        "separate_memory_processes": memory,
    }
    text = json.dumps(receipt, indent=2, allow_nan=False) + "\n"
    if args.output:
        args.output.write_text(text)
    else:
        print(text, end="")


if __name__ == "__main__":
    main()
