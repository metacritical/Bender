#!/usr/bin/env python3
"""AI-authored runner for the opt-in stock matrix-multiply phase profile."""

import argparse
from hashlib import sha256
import io
import json
import math
import os
from pathlib import Path
import platform
import shlex
import struct
import subprocess
import tarfile
import tempfile

from instrument import BENDER_SOURCES, BENDER_WORKLOAD, C_SOURCE, HERE, ROOT, bender_sources, c_source


DSFMT_TAG = "2.2.4"
DSFMT_ARCHIVE = "39682961ecfba621a98dbb6610b6ae2b7d6add450d4f08d8d4edd0e10abd8174"
DSFMT_FILES = ("dSFMT.c", "dSFMT.h", "dSFMT-common.h", "dSFMT-params.h", "dSFMT-params19937.h")
ATOL = RTOL = 1e-12


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def command(argv, env=None):
    argv = list(map(str, argv))
    proc = subprocess.run(argv, env=env, cwd=ROOT, text=True, capture_output=True, timeout=600)
    if proc.returncode:
        raise ValueError(f"{shlex.join(argv)} exited {proc.returncode}\n{proc.stderr}{proc.stdout}")
    return proc.stdout.strip()


def dsfmt_sources(archive, out):
    if archive is None:
        archive = out / "dsfmt.tar.gz"
        url = f"https://codeload.github.com/MersenneTwister-Lab/dSFMT/tar.gz/refs/tags/v{DSFMT_TAG}"
        command(["curl", "-fLsS", "--max-time", "90", url, "-o", archive])
    data = archive.read_bytes()
    if sha256(data).hexdigest() != DSFMT_ARCHIVE:
        raise ValueError("dSFMT archive differs from the stock runner's pinned archive")
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as tar:
        for name in DSFMT_FILES:
            with tar.extractfile(f"dSFMT-{DSFMT_TAG}/{name}") as source:
                (out / name).write_bytes(source.read())


def blas_flags(prefix):
    if prefix:
        lib = prefix / "lib"
        return [f"-I{prefix / 'include'}"], [f"-L{lib}", f"-Wl,-rpath,{lib}", "-lopenblas"]
    return (shlex.split(command(["pkg-config", "--cflags", "openblas"])),
            shlex.split(command(["pkg-config", "--libs", "openblas"])))


def measured(seconds, detail):
    return {"status": "measured", "seconds": seconds, "detail": detail}


def phases(arm, samples):
    def duration(*intervals):
        return [sum(t[end] - t[start] for start, end in intervals) for t in samples]

    def stage(detail, *intervals):
        return measured(duration(*intervals), detail)

    result = {
        "matrix_generation": stage(
            "Uniform RNG fill of both allocated inputs, including writes and first-touch costs.", (3, 4), (7, 8)),
        "allocation": stage(
            "Three tensor allocations and initialization." if arm == "bender"
            else "Three malloc calls; no explicit initialization.", (1, 2), (5, 6), (9, 10)),
        "data_conversion": {
            "status": "absent",
            "detail": ("Contiguous CPU f64 tensors need no casting, packing or transfer." if arm == "bender"
                       else "Native column-major f64 buffers go directly to CBLAS; internal packing is opaque."),
        },
        "result_observation": stage("Read C[0,0] (and assert nonnegative in C).", (13, 14)),
    }
    if arm == "bender":
        result["library_dispatch"] = stage(
            "Matmul API entry, validation, option and argument handling, and result return, "
            "excluding output allocation and the GEMM invocation.", (15, 9), (10, 11), (12, 13))
        result["multiplication"] = stage(
            "Linked la-gemm-raw call, including cache blocking, task setup and worker synchronization when used.",
            (11, 12))
        result["other_driver_work"] = stage(
            "RNG API setup and returns, plus driver and clock-probe overhead.", (0, 1), (2, 3), (4, 5), (6, 7), (8, 15))
        result["deallocation"] = {"status": "outside_timing", "detail": "Bender explicitly collects between samples."}
    else:
        result["library_dispatch"] = {
            "status": "included",
            "in": "multiplication",
            "detail": "The direct CBLAS call exposes no boundary for dispatch inside OpenBLAS.",
        }
        result["multiplication"] = stage("Complete CBLAS DGEMM call, including internal dispatch and any packing.", (11, 12))
        result["other_driver_work"] = stage(
            "Work between malloc, RNG and DGEMM calls, including clock probes.",
            (0, 1), (2, 3), (4, 5), (6, 7), (8, 9), (10, 11))
        result["deallocation"] = measured(
            [t[13] - t[12] + t[15] for t in samples],
            "Input frees and separately timed result free; the final result free follows untimed capture.")
    return result


def read_profile(stdout, arm, expected):
    meta, rows = {}, []
    for line in stdout.splitlines():
        label, _, payload = line.partition(",")
        if label == "times":
            row = [float(s) for s in payload.split(",")]
            if len(row) != 16 or row[0] != 0 or not all(math.isfinite(t) and t >= 0 for t in row):
                raise ValueError(f"invalid {arm} timer samples: {line}")
            stamps = row[:15] if arm == "c" else row[:9] + row[15:] + row[9:15]
            if any(before > after for before, after in zip(stamps, stamps[1:])):
                raise ValueError(f"nonmonotonic {arm} timer samples: {line}")
            rows.append(row)
        elif label == "threads" and label not in meta:
            meta[label] = int(payload)
        elif label == "blas" and arm == "c" and label not in meta:
            meta[label] = payload
        else:
            raise ValueError(f"unexpected {arm} output: {line}")
    if len(rows) != expected or meta.get("threads", 0) < 1:
        raise ValueError(f"invalid {arm} profile sample count or thread metadata")
    if arm == "c" and (meta["threads"] != 1 or not meta.get("blas")):
        raise ValueError("expected a reported single-thread OpenBLAS configuration")
    if arm == "bender":
        meta["automatic_thread_cap"] = meta.pop("threads")
    return {**meta, "phases": phases(arm, rows)}


def verify(native, replay, n):
    count = n * n
    size = 8 * count
    native = memoryview(native.read_bytes())
    replay = memoryview(replay.read_bytes())
    if len(native) != 3 * size or len(replay) != 3 * size:
        raise ValueError("matrix artifacts have the wrong byte count")
    if native[:2 * size] != replay[:2 * size]:
        raise ValueError("the replay backend received different input elements")
    a = native[:size]
    b = native[size:2 * size]
    for operand in (a, b):
        if any(not 0 <= v < 1 for (v,) in struct.iter_unpack("<d", operand)):
            raise ValueError("input contains values outside the expected uniform range")
    values = native[2 * size:]
    max_abs, max_rel = 0.0, 0.0
    for i, ((actual,), (expected,)) in enumerate(zip(struct.iter_unpack("<d", replay[2 * size:]),
                                                    struct.iter_unpack("<d", values))):
        diff = abs(actual - expected)
        if not math.isfinite(actual) or not math.isfinite(expected) or diff > ATOL + RTOL * abs(expected):
            raise ValueError(f"product mismatch at {divmod(i, n)}: replay={actual}, native={expected}")
        max_abs = max(max_abs, diff)
        max_rel = max(max_rel, diff / abs(expected) if expected else 0.0)
    return {
        "a_row_major_f64le_sha256": sha256(a).hexdigest(),
        "b_row_major_f64le_sha256": sha256(b).hexdigest(),
        "inputs_bit_identical": True,
        "cells_compared": count,
        "max_absolute_error": max_abs,
        "max_relative_error_at_nonzero_cells": max_rel,
    }


def profile(options, work):
    bender_sources(work)
    c_source(work)
    dsfmt_sources(options.dsfmt_archive, work)
    includes, libs = blas_flags(options.blas_prefix)
    c = work / "profile-c"
    build = [*shlex.split(options.cc), "-std=c99", "-O2", *includes, f"-I{work}",
             f"-I{(ROOT / C_SOURCE).parent}", HERE / "profile.c", *libs, "-lm", "-lpthread", "-o", c]
    command(build)
    env = {**os.environ, "BENDER_NO_PROFILE": "1", "OPENBLAS_NUM_THREADS": "1",
           "OMP_NUM_THREADS": "1", "OMP_DYNAMIC": "FALSE", "GOTO_NUM_THREADS": "1"}
    bender = [options.bender, "-R", HERE / "profile.ben"]
    bender_hash = digest(options.bender)
    bender_version = command([options.bender, "--version"], env)
    args = [options.size, work, options.samples, options.warmups]
    bender_load = os.getloadavg()[0]
    bender_profile = read_profile(command([*bender, "profile", *args], env), "bender", options.samples)
    c_load = os.getloadavg()[0]
    c_profile = read_profile(command([c, "profile", *args], env), "c", options.samples)
    command([c, "replay", *args], env)
    command([*bender, "replay", *args], env)
    if digest(options.bender) != bender_hash:
        raise ValueError("the supplied Bender executable changed during profiling")
    return {
        "kind": "matrix_multiply_phase_profile",
        "version": 1,
        "shape": [options.size, options.size],
        "samples": options.samples,
        "warmups": options.warmups,
        "host": platform.platform(),
        "bender": {**bender_profile, "load1": bender_load, "version": bender_version, "binary_sha256": bender_hash,
                   "BENDER_NUM_THREADS": env.get("BENDER_NUM_THREADS"),
                   "BENDER_NATIVE_EXECUTORS": env.get("BENDER_NATIVE_EXECUTORS")},
        "c": {**c_profile, "load1": c_load, "binary_sha256": digest(c),
              "build_command": [str(arg).replace(str(work), "$WORK").replace(str(ROOT), "$ROOT")
                                for arg in build],
              "dsfmt_archive_sha256": DSFMT_ARCHIVE},
        "source_sha256": {p: digest(ROOT / p) for p in (*BENDER_SOURCES, BENDER_WORKLOAD, C_SOURCE,
                          "bench/micro/upstream/c/randmtzig.c")},
        "verification": {
            "absolute_tolerance": ATOL,
            "relative_tolerance": RTOL,
            "bender_inputs_replayed_by_c": verify(work / "bender-native.bin", work / "c-replay.bin", options.size),
            "c_inputs_replayed_by_bender": verify(work / "c-native.bin", work / "bender-replay.bin", options.size),
        },
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--cc", default=os.getenv("CC", "cc"))
    parser.add_argument("--blas-prefix", type=Path, help="OpenBLAS include/lib prefix; default: pkg-config")
    parser.add_argument("--dsfmt-archive", type=Path, help="local pinned dSFMT 2.2.4 .tar.gz; default: download")
    parser.add_argument("--size", type=int, default=1000, help="square side, even, 20–1000")
    parser.add_argument("--samples", type=int, default=5)
    parser.add_argument("--warmups", type=int, default=1)
    options = parser.parse_args()
    if not (20 <= options.size <= 1000 and options.size % 2 == 0
            and 1 <= options.samples <= 100 and 0 <= options.warmups <= 100):
        parser.error("size must be even and 20–1000, samples 1–100, warmups 0–100")
    try:
        options.bender = options.bender.resolve(strict=True)
        if options.blas_prefix:
            options.blas_prefix = options.blas_prefix.resolve(strict=True)
        with tempfile.TemporaryDirectory(prefix="bender-matrix-profile-") as tmp:
            result = profile(options, Path(tmp))
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        parser.exit(1, f"profile-matrix: {exc}\n")
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
