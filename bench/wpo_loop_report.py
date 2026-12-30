"""Verify and publish the 05d795ddf loop-number capture without executing it.

AI-authored by OpenAI GPT-6.2 Sol Fast.
"""

import argparse
import csv
import hashlib
import json
import math
from pathlib import Path, PurePosixPath
import statistics
from zipfile import BadZipFile, ZipFile

from wpo_array_transfer import build_settings
from wpo_loop_numbers import ARMS, WORKLOADS
from wpo_semantic_coverage import SETTINGS, check_arithmetic, machine_emission
from wpo_spec_layout import AOT_FLAGS, C_FLAGS, GAME, sha256


REVISION = "05d795ddf6ed216ad4e0b4938cd686571070b227"
VERSION = "1.0.0-05d795ddf"
PLATFORM = "macOS-26.6.2-arm64-arm-64bit-Mach-O"
CLI_SHA256 = "729838d0b0ca94ca8a3124a29863101ccd867aee87e81f3190e8955d436861e5"
ARCHIVE_SHA256 = "0667605adb3c4d4b9c056a337749fbac476f92a206875d55119531dd01fa108f"
INPUTS = {"fannkuch": ("7", "9"), "nbody": ("1000", "300000"), "spectralnorm": ("100", "800")}
LARGE_OUTPUTS = {
    "fannkuch": "8240a83dc671a1906b1f4ce51a46866362bec862c62128f4429ec1f3e7bf1bb8",
    "nbody": "bfb096f83aeaf318da4225f15d0a8b471ec431166a4355dc499dfbf3b7519d9a",
    "spectralnorm": "b5be7bffdca4020a8ce5a6388315a1ec0440eb2e9c9c50b256201570a737e578",
}
SPAN_COUNTS = {"fannkuch": 1, "nbody": 18, "spectralnorm": 4,
               "extended-nbody": 18, "extended-spectral-norm": 4}
APPLICATIONS = frozenset((
    *SPAN_COUNTS, "fasta", "binary-trees", "mandelbrot", "revcomp", "k-nucleotide",
    "regex-redux", "extended-lru", "extended-coro-prime-sieve", "extended-json-serde",
))
SWITCHES = ("BENDER_WPO_LOCAL_NUMBERS", "BENDER_WPO_AOT_LOCAL_NUMBERS", "BENDER_WPO_LOOP_NUMBERS")
CSV_HEADER = (
    "revision", "platform", "workload", "check_n", "n", "phase", "block", "position",
    "arm", "elapsed_ms", "median_ms", "load_before_1m", "load_after_1m",
    "binary_sha256", "native_c_sha256", "vm_stdout_sha256",
)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique_object(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "duplicate JSON key")
    return result


def read_json(read, path):
    try:
        return json.loads(read(path), object_pairs_hook=unique_object)
    except ValueError as exc:
        raise ValueError(f"{path}: {exc}") from exc


def census(read, label, enabled):
    report = read_json(read, f"{label}/semantic-coverage.json")
    require(report["schema"] == 1 and report["bender-version"] == VERSION
            and report["bender-sha256"] == CLI_SHA256
            and read(f"{label}/bender-version.log").strip() == VERSION.encode(),
            f"{label}: census identity differs")
    require(report["settings"] == {**SETTINGS, **dict.fromkeys(SWITCHES, str(int(enabled)))},
            f"{label}: unexpected census settings")
    applications = report["applications"]
    require(applications.keys() == APPLICATIONS, f"{label}: incomplete application panel")
    for name, row in {**applications, **{n: report[n] for n in ("control", "refusal", "local-control")}}.items():
        path = f"{label}/{name}"
        require(read_json(read, f"{path}/registry.json") == {k: row[k] for k in ("entry", "imports")},
                f"{path}: registry differs")
        for unit in [row["entry"], *row["imports"]]:
            check_arithmetic(unit)
        if name == "refusal":
            require(row["machine-emission"] == {"status": "skipped"}, f"{path}: expected analysis only")
            continue
        native = read(f"{path}/native/native.c")
        observed = machine_emission(native, read(f"{path}/emission.log").decode(errors="replace"))
        require(observed == row["machine-emission"], f"{path}: native emission differs")
        guarded_count = SPAN_COUNTS.get(name, int(name == "local-control")) if enabled else 0
        local_count = guarded_count + (2 if enabled and name == "local-control" else 0)
        require(len(observed["local-spans"]) == local_count
                and len(observed["guarded-loop-spans"]) == guarded_count,
                f"{path}: unexpected local span coverage")
        if name in applications:
            require(not observed["frames"], f"{path}: unexpected whole machine frame")
    return applications


def verify_build(read, path, name, arm, build):
    require(sha256(read(f"{path}/{arm}")) == build["binary"], f"{path}/{arm}: binary SHA-256 differs")
    argv = build["argv"]
    if arm == "c":
        require(not build["settings"] and tuple(argv[-8:-4]) == C_FLAGS
                and argv[-4].endswith(f"/ports/c/{name}.c") and argv[-3] == "-o"
                and argv[-2].endswith("/c") and argv[-1] == "-lm",
                f"{path}/{arm}: unexpected C build")
        return []
    probe = arm in ("probe", "boxed-probe")
    boxed = arm == "boxed-probe"
    full = arm in ("full", "full-loops")
    enabled = probe or arm in ("loops", "full-loops")
    output = argv[7]
    require(argv == [argv[0], "--aot", argv[2], *AOT_FLAGS, "-o", output,
                     *(["--native-telemetry"] if probe else [])]
            and argv[2].endswith(f"/{name}.ben") and PurePosixPath(output).name == arm,
            f"{path}/{arm}: unexpected AOT command")
    settings = build_settings("native" if arm == "native" else "off")
    settings.update(BENDER_NATIVE_EXECUTORS="1", BENDER_WPO_NOTES="1", BENDER_WPO_SITES=str(int(probe)))
    settings.update(dict.fromkeys(SWITCHES, str(int(enabled))))
    if full:
        settings.update(BENDER_WPO_GLOBAL_ARRAYS="1", BENDER_WPO_UNBOXED_LENGTH_I32="1",
                        BENDER_WPO_I32_FULL_WRITE="1")
    if boxed:
        settings["BENDER_NATIVE_LOOP_STRIP"] = "0"
    require(build["settings"] == settings, f"{path}/{arm}: unexpected AOT settings")
    native = read(f"{path}/{arm}-native/native.c")
    observed = machine_emission(native, read(f"{path}/{arm}.log").decode(errors="replace"))
    spans = observed["local-spans"]
    require(observed["native-c-sha256"] == build["native"], f"{path}/{arm}: native C SHA-256 differs")
    require(spans == observed["guarded-loop-spans"]
            and [[str(s["id"]), s["name"], str(s["pc"]), str(s["resume"])] for s in spans] == build["spans"]
            and len(spans) == (SPAN_COUNTS[name] if enabled else 0),
            f"{path}/{arm}: unexpected span plan")
    require(native.count(b"/* WPO i32 full overwrite */") == int(full),
            f"{path}/{arm}: unexpected signed full-write selection")
    require((b"#define NXLS_BYTES() return nxls_" in native) != boxed,
            f"{path}/{arm}: unexpected ordinary loop-strip emission")
    return spans


def site_totals(profile, spans, source, forced):
    require(profile["schema"] == 1 and profile["dropped"] == profile["truncated"] == 0,
            "incomplete site telemetry")
    widths = {(s["name"], s["pc"]): s["resume"] - s["pc"] for s in spans}
    require(len(widths) == len(spans) and all(w > 0 for w in widths.values()), "invalid span plan")
    totals, seen = {}, set()
    for site in profile["sites"]:
        hits, misses = site["span_hits"], site["span_misses"]
        require(all(type(c) is int and c >= 0 for c in (hits, misses)), "invalid span counters")
        if not (hits or misses):
            continue
        key = site["name"], site["pc"]
        require(site["source"] == source and key in widths and key not in seen, "unexpected span counter site")
        require(not (forced and hits), "forced-deoptimization probe recorded a hit")
        seen.add(key)
        counts = totals.setdefault(site["name"], {"hits": 0, "misses": 0, "arithmetic": 0})
        counts["hits"] += hits
        counts["misses"] += misses
        counts["arithmetic"] += hits * widths[key]
    return totals


def verify_probes(read, path, name, result, plans):
    normal = name == "fannkuch"
    labels = ("probe", "probe-forced") if normal else (
        "probe", "probe-forced", "boxed-probe", "boxed-probe-forced")
    require(result["probes"].keys() == set(labels), f"{path}: missing or extra probe")
    for label in labels:
        arm = label.removesuffix("-forced")
        forced = label != arm
        profile = read_json(read, f"{path}/{label}.json.sites.json")
        totals = site_totals(profile, plans[arm], result["builds"][arm]["argv"][2], forced)
        require(totals == result["probes"][label], f"{path}/{label}: probe totals differ")
        if forced:
            require(bool(totals), f"{path}/{label}: no forced misses recorded")
        elif normal or arm == "boxed-probe":
            require(any(c["hits"] for c in totals.values()), f"{path}/{label}: no span executed")
        else:
            require(not totals, f"{path}/{label}: expected zero span attempts with ordinary strips")
    require(result["executed"] is normal, f"{path}: incorrect normal execution status")


def valid_sample(value, *, allow_zero=False):
    return (type(value) in (int, float) and math.isfinite(value)
            and (value >= 0 if allow_zero else value > 0))


def timing_rows(name, result, arms, stdout_hash):
    blocks = result["blocks"]
    warm = result["warm"]
    size = len(arms)
    require(len(blocks) == size and tuple(warm) == arms
            and all(valid_sample(v) for v in warm.values()), f"{name}: incomplete timings")
    offsets = [i // 2 if i % 2 == 0 else -(i + 1) // 2 for i in range(size)]
    for index, block in enumerate(blocks):
        order = tuple(arms[(index + offset) % size] for offset in offsets)
        require(tuple(block["ms"]) == order and all(valid_sample(v) for v in block["ms"].values()),
                f"{name}: invalid block {index + 1} samples or order")
        require(len(block["load"]) == 2 and all(valid_sample(v, allow_zero=True) for v in block["load"]),
                f"{name}: invalid block {index + 1} load")
    medians = {arm: statistics.median(b["ms"][arm] for b in blocks) for arm in arms}
    wins = sum(b["ms"]["loops"] < b["ms"]["wpo"] for b in blocks)
    require(result["median_ms"] == medians and type(result["wins"]) is int and result["wins"] == wins,
            f"{name}: timing summary differs")
    for block, sample in enumerate([{"ms": warm, "load": ("", "")}, *blocks]):
        for position, (arm, elapsed) in enumerate(sample["ms"].items(), 1):
            build = result["builds"].get(arm, {})
            yield (REVISION, PLATFORM, name, *result["inputs"], "block" if block else "warmup",
                   block, position, arm, elapsed, medians[arm], *sample["load"],
                   build.get("binary", ""), build.get("native", ""), stdout_hash)


def verify(read):
    summary = read_json(read, "apps/summary.json")
    require((summary["revision"], summary["version"], summary["platform"], summary["cli"])
            == (REVISION, VERSION, PLATFORM, CLI_SHA256), "application capture identity differs")
    require(summary["workloads"].keys() == set(WORKLOADS), "incomplete application timing panel")
    baseline, panel = census(read, "baseline", False), census(read, "panel", True)
    for name in panel:
        require(baseline[name]["source-sha256"] == panel[name]["source-sha256"],
                f"{name}: census source differs")
        for field in ("definitions", "capture", "verified-ssa-rows"):
            require(baseline[name]["entry"][field] == panel[name]["entry"][field],
                    f"{name}: census {field} differs")

    rows = []
    for name in WORKLOADS:
        path = f"apps/{name}"
        result = summary["workloads"][name]
        # JSON object order records both the warmup and within-block launch order.
        details = read_json(read, f"{path}/results.json")
        require(json.dumps(result) == json.dumps(details), f"{path}: application summary differs")
        small, large = INPUTS[name]
        require(result["inputs"] == [small, large], f"{path}: unexpected inputs")
        fixture = GAME / "expected" / f"{name}.{small}.out"
        require(read(f"{path}/vm-{small}.out") == fixture.read_bytes(), f"{path}: check oracle differs")
        stdout_hash = sha256(read(f"{path}/vm-{large}.out"))
        require(stdout_hash == LARGE_OUTPUTS[name], f"{path}: timed-input oracle differs")
        compiled = (*ARMS, "full", "full-loops") if name == "fannkuch" else ARMS
        arms = (*compiled, "sbcl", "chez")
        probes = ("probe",) if name == "fannkuch" else ("probe", "boxed-probe")
        require(result["builds"].keys() == set((*compiled, *probes))
                and tuple(result["launch"]) == arms and result["unscored"] == {},
                f"{path}: incomplete arm set")
        sources = (GAME / f"{name}.ben", GAME / f"ports/c/{name}.c",
                   GAME / f"sbcl-best/{name}.lisp", GAME / f"ports/chez/{name}.ss")
        require(result["sources"] == {p.name: sha256(p.read_bytes()) for p in sources}
                and result["sources"][sources[0].name] == panel[name]["source-sha256"],
                f"{path}: source hashes differ")
        for arm in compiled:
            argv = result["launch"][arm]
            output = result["builds"][arm]["argv"][-2 if arm == "c" else -1]
            require(argv == [output, large], f"{path}/{arm}: unexpected launch")
        sbcl, chez = (result["launch"][arm] for arm in ("sbcl", "chez"))
        require(len(sbcl) == 9 and sbcl[1:6] == [
                    "--noinform", "--no-userinit", "--no-sysinit", "--non-interactive", "--load"]
                and PurePosixPath(sbcl[6]).name == "game.fasl" and sbcl[7:] == ["--eval", f"(game-main {large})"]
                and len(chez) == 4 and chez[1] == "--script"
                and chez[2].endswith(f"/ports/chez/{name}.ss") and chez[3] == large,
                f"{path}: unexpected peer commands")
        plans = {arm: verify_build(read, path, name, arm, build)
                 for arm, build in result["builds"].items()}
        for arm in (*probes, "loops", *(["full-loops"] if name == "fannkuch" else [])):
            require(plans[arm] == panel[name]["machine-emission"]["guarded-loop-spans"],
                    f"{path}/{arm}: span plan differs from census")
        verify_probes(read, path, name, result, plans)
        rows.extend(timing_rows(name, result, arms, stdout_hash))
    return rows


def verify_path(path):
    if path.is_dir():
        return verify(lambda name: (path / name).read_bytes())
    with path.open("rb") as stream:
        digest = hashlib.sha256()
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
        require(digest.hexdigest() == ARCHIVE_SHA256, "archive SHA-256 differs")
        with ZipFile(stream) as archive:
            return verify(archive.read)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", required=True, type=Path, metavar="ZIP_OR_DIRECTORY")
    parser.add_argument("--csv", type=Path, help="write all warmup and measured elapsed samples")
    args = parser.parse_args()
    try:
        rows = verify_path(args.verify)
        if args.csv:
            require(args.csv.resolve() != args.verify.resolve(), "CSV would overwrite the evidence")
            with args.csv.open("w", encoding="utf-8", newline="") as stream:
                writer = csv.writer(stream, lineterminator="\n")
                writer.writerow(CSV_HEADER)
                writer.writerows(rows)
    except (OSError, ValueError, TypeError, KeyError, IndexError, AttributeError, BadZipFile) as exc:
        parser.error(str(exc))
    print(f"Verified {len(WORKLOADS)} timed workloads, both 14-application censuses and "
          f"{len(rows)} elapsed samples ({sum(row[5] == 'warmup' for row in rows)} warmup).")


if __name__ == "__main__":
    main()
