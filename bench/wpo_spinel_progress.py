"""Reproduce the nine-input historical Spinel ledger from verified Game CSVs.

For an archive audit, --extract-reference ARCHIVE writes the aggregate CSV
to stdout. Both modes are offline. AI-authored by OpenAI GPT-6.2 Sol Fast.
"""

import argparse
import csv
from decimal import Decimal
from hashlib import sha256
from io import BytesIO, StringIO
from itertools import permutations
import json
import math
from pathlib import Path
import re
from statistics import geometric_mean, median
import sys
from zipfile import BadZipFile, ZipFile

from wpo_game_progress import ARMS, CASES, GAME, PINS, digest, expected, orders, require


RESULTS = Path(__file__).resolve().parent / "results"
CAPTURE = RESULTS / "wpo-game-8062a53f6.csv"
REFERENCE = RESULTS / "wpo-spinel-reference-cfd899cfe.csv"
ARCHIVE = "bender-spinel-ms-cfd899cfe.zip"
ARCHIVE_SHA256 = "f2e33c38fcd4eaea26ab4fa201c8d2aca01563b5b341b73fa5c2526f9855d02a"
OLD_WPO = "cfd899cfe457e99bcbaa4b63d6f4c7afbf482d03"
SPINEL = "c8adb1c62cf702d16df37a083071464df8c105fa"
INPUTS = {name: str(size) if size else "FASTA 400000" for name, size in CASES.items()}
MUTABLE_PORTS = {"fasta", "revcomp", "k-nucleotide"}
HISTORICAL_ARMS = ("bender", "c", "spinel")
HISTORICAL_BLOCKS = 6
SMALL_ORACLES = {
    "fasta": "fasta.1000", "binary-trees": "binary-trees.10",
    "mandelbrot": "mandelbrot.200", "revcomp": "revcomp.1000",
    "k-nucleotide": "knucleotide.1000", "regex-redux": "regexredux.1000",
    "nbody": "nbody.1000", "spectralnorm": "spectralnorm.100", "fannkuch": "fannkuch.7",
}
ARCHIVE_FIELDS = ("workload input Bender_WPO_ms Spinel_ms C_ms Bender_minus_Spinel_ms "
                  "Bender_wins load_flagged_blocks Ruby_source JIT_entries").split()
REFERENCE_FIELDS = ("workload input historical_wpo_ms spinel_ms load_flagged_blocks "
                    "ruby_source ruby_sha256 stdin_sha256 stdout_sha256").split()
CAPTURE_FIELDS = ("revision workload input block position arm elapsed_ms median_ms "
                  "load_before_1m load_after_1m stdout_sha256 binary_sha256").split()


def csv_rows(stream, fields):
    reader = csv.reader(stream, strict=True)
    require(next(reader, None) == fields, "unexpected CSV header")
    for values in reader:
        require(len(values) == len(fields), f"wrong number of columns at line {reader.line_num}")
        yield dict(zip(fields, values))


def index_cases(rows):
    cases = {}
    for row in rows:
        name = row["workload"]
        require(name in CASES and name not in cases, f"unexpected or duplicate workload: {name}")
        require(row["input"] == INPUTS[name], f"{name}: input mismatch")
        cases[name] = row
    require(cases.keys() == CASES.keys(), "incomplete nine-workload catalog")
    return cases


def stdin_hash(name):
    return "" if CASES[name] else (PINS / "input.400000.fa.sha256").read_text().strip()


def ruby_source(name):
    return "String.new" if name in MUTABLE_PORTS else "original"


def check_archived_run(run, args, stdin, stdout, label):
    require(run["argv"][1:] == args and (Path(run["stdin"]).name if run["stdin"] else None) == stdin,
            f"{label}: archived input mismatch")
    require(run["status"] == 0 and run["stdout_sha256"] == stdout,
            f"{label}: archived output mismatch")
    require(type(run["elapsed_ns"]) is int and run["elapsed_ns"] > 0,
            f"{label}: missing archived timing")


def check_ruby_build(archive, name, build, case):
    original = archive.read(f"{name}/original.rb")
    require(sha256(original).hexdigest() == build["src_sha256"]
            == digest(GAME / f"ports/ruby/{name}.rb"), f"{name}: original Ruby source mismatch")
    source = original
    if name in MUTABLE_PORTS:
        source = archive.read(f"{name}/{name}.rb")
        assignment = b'line = ""' if name == "fasta" else b'bases = ""'
        require(source == original.replace(assignment, assignment.replace(b'""', b"String.new")),
                f"{name}: unexpected Ruby source changes")
    selected = build["variant"] if name in MUTABLE_PORTS else build
    source_hash = sha256(source).hexdigest()
    require(source_hash == selected["src_sha256"] and selected["rc"] == 0 and selected["ok"] is True
            and selected["binary"] == case["binaries"]["spinel"],
            f"{name}: archived Spinel build mismatch")
    oracle = SMALL_ORACLES[name]
    small_stdout = digest(GAME / f"expected/{oracle}.out")
    require(small_stdout == build["expected"], f"{name}: small oracle mismatch")
    args = [oracle.split(".")[1]] if CASES[name] else []
    check_archived_run(selected["check"], args, None if args else "input.1000.fa", small_stdout,
                       f"{name}/small")
    return source_hash, selected["check"]["argv"][0]


def extract_reference(path):
    data = path.read_bytes()
    require(sha256(data).hexdigest() == ARCHIVE_SHA256, "historical ZIP SHA-256 mismatch")
    with ZipFile(BytesIO(data)) as archive:
        published = index_cases(csv_rows(StringIO(archive.read("comparison-ms.csv").decode("utf-8")),
                                         ARCHIVE_FIELDS))
        results = json.loads(archive.read("results.json"))
        builds = json.loads(archive.read("builds.json"))
        require(results.keys() == builds.keys() == CASES.keys(), "incomplete archive catalog")
        rows = []
        for name, size in CASES.items():
            case, summary = results[name], published[name]
            args = [str(size)] if size else []
            stdin, stdout = stdin_hash(name), expected(name)
            source = ruby_source(name)
            require(case["verified"] is True and case["args"] == args
                    and case["stdin_sha256"] == (stdin or None) and case["expected"] == stdout
                    and case["variant"] == summary["Ruby_source"] == source,
                    f"{name}: archived case mismatch")
            source_hash, spinel_binary_path = check_ruby_build(archive, name, builds[name], case)
            blocks = case["blocks"]
            require([b["index"] for b in blocks] == list(range(-1, HISTORICAL_BLOCKS))
                    and {tuple(b["order"]) for b in blocks[1:]} == set(permutations(HISTORICAL_ARMS)),
                    f"{name}: incomplete archived timing blocks")
            for block in blocks:
                require(block["runs"].keys() == set(HISTORICAL_ARMS) and type(block["flagged"]) is bool,
                        f"{name}: invalid archived block")
                require(block["runs"]["spinel"]["argv"][0] == spinel_binary_path,
                        f"{name}: timed Spinel binary differs from small check")
                for arm, run in block["runs"].items():
                    check_archived_run(run, args, None if size else "input.400000.fa", stdout,
                                       f"{name}/{arm}/block {block['index']}")
            timed = blocks[1:]
            flagged = sum(b["flagged"] for b in timed)
            require(summary["load_flagged_blocks"] == str(flagged), f"{name}: archived load count")
            for arm, field in (("bender", "Bender_WPO_ms"), ("spinel", "Spinel_ms")):
                # Keep the published millisecond rounding exact at half-microsecond ties.
                ms = median(Decimal(b["runs"][arm]["elapsed_ns"]) for b in timed) / 1_000_000
                require(summary[field] == f"{ms:.3f}", f"{name}/{arm}: archived median mismatch")
            rows.append([name, INPUTS[name], summary["Bender_WPO_ms"], summary["Spinel_ms"],
                         flagged, source, source_hash, stdin, stdout])
    return rows


def number(value, minimum, label):
    try:
        val = float(value)
    except ValueError as error:
        raise ValueError(f"{label}: missing or invalid number {value!r}") from error
    require(math.isfinite(val) and val >= minimum, f"{label}: invalid number {value!r}")
    return val


def read_reference(path):
    with path.open(encoding="utf-8", newline="") as stream:
        cases = index_cases(csv_rows(stream, REFERENCE_FIELDS))
    for name, row in cases.items():
        require(row["stdin_sha256"] == stdin_hash(name) and row["stdout_sha256"] == expected(name),
                f"{name}: historical input/output digest mismatch")
        require(row["ruby_source"] == ruby_source(name)
                and re.fullmatch("[0-9a-f]{64}", row["ruby_sha256"]),
                f"{name}: invalid historical Ruby provenance")
        require(row["load_flagged_blocks"] in {str(i) for i in range(HISTORICAL_BLOCKS + 1)},
                f"{name}: invalid historical load count")
        for field in ("historical_wpo_ms", "spinel_ms"):
            number(row[field], 0.001, f"{name}/{field}")
    return cases


def read_capture(path, reference):
    with path.open(encoding="utf-8", newline="") as stream:
        rows = list(csv_rows(stream, CAPTURE_FIELDS))
    revisions = {row["revision"] for row in rows}
    require(len(revisions) == 1, "capture must have exactly one revision")
    revision = revisions.pop()
    require(re.fullmatch("[0-9a-f]{40}", revision), "invalid capture revision")
    schedule = {(str(block), str(pos)): arm for block, order in enumerate(orders())
                for pos, arm in enumerate(order)}
    seen, loads = set(), {}
    samples = {(name, arm): [] for name in CASES for arm in ARMS}
    for row in rows:
        name, arm = row["workload"], row["arm"]
        slot = (row["block"], row["position"])
        label = f"{name}/{arm}/block {slot[0]} position {slot[1]}"
        require(name in CASES and row["input"] == INPUTS[name], f"{label}: input mismatch")
        require(schedule.get(slot) == arm, f"{label}: unexpected block, position or arm")
        require((name, slot) not in seen, f"{label}: duplicate launch")
        seen.add((name, slot))
        require(row["stdout_sha256"] == reference[name]["stdout_sha256"],
                f"{label}: output digest mismatch")
        require(re.fullmatch("[0-9a-f]{64}", row["binary_sha256"]), f"{label}: invalid binary digest")
        load = tuple(number(row[field], 0, label) for field in ("load_before_1m", "load_after_1m"))
        require(load == loads.setdefault((name, slot[0]), load), f"{label}: inconsistent block load")
        elapsed = number(row["elapsed_ms"], 1e-6, label)
        reported = number(row["median_ms"], 1e-6, label)
        samples[name, arm].append((elapsed, reported, row["binary_sha256"]))
    require(len(seen) == len(CASES) * len(schedule), "incomplete nine-workload timing blocks")
    medians = {}
    for key, runs in samples.items():
        label = "/".join(key)
        require(len({run[2] for run in runs}) == 1, f"{label}: mixed binaries in one arm")
        elapsed = median(run[0] for run in runs)
        require(all(math.isclose(run[1], elapsed, rel_tol=1e-12) for run in runs),
                f"{label}: reported median does not match timing samples")
        medians[key] = elapsed
    load_values = [load for pair in loads.values() for load in pair]
    return revision, medians, (min(load_values), max(load_values))


def gap_metrics(value, spinel):
    gap = value - spinel
    return gap, value / spinel, 100 * (max(gap, 0) / value)


def report(capture):
    reference = read_reference(REFERENCE)
    revision, medians, load = read_capture(capture, reference)
    ratios = {"Old WPO": [], "WPO": [], "Uniform candidate": []}
    flagged = sum(int(row["load_flagged_blocks"]) for row in reference.values())
    lines = [
        "## Historical Spinel comparison (unscored)",
        "",
        f"AI-generated ledger. Game capture: `{capture.name}` (Bender `{revision}`). Historical archive: "
        f"`{ARCHIVE}` (Bender `{OLD_WPO}`, Spinel `{SPINEL}`), SHA-256 `{ARCHIVE_SHA256}`.",
        "",
        f"The macOS ARM64 archive flagged {flagged}/{len(CASES) * HISTORICAL_BLOCKS} timed blocks "
        "for competing CPU activity. All six timed blocks per input remain in the historical medians. "
        "Spinel used the String.new port variants on FASTA, revcomp and k-nucleotide.",
        f"The Game capture retained all eight timed blocks per input "
        f"(one-minute load {load[0]:.2f}–{load[1]:.2f}). The uniform candidate is the capture's "
        "`experimental` arm for every input. Build flags and stdin bytes are checked by the Game "
        "verifier before CSV export.",
        "The build commands and timing sessions differ. Matching input labels and output digests "
        "support historical comparison only. Genuine parity requires fresh, paired, "
        "output-verified measurements on all nine inputs with controlled load. "
        "Neither a favorable row nor the geometric mean qualifies a policy for promotion.",
        "",
        "Gap = Bender − archived Spinel; ratio = Bender / archived Spinel. "
        "Reduction to tie = positive gap / that arm’s Bender median (0% if already at or below).",
        "",
        "| Workload | Input | Old WPO ms | Spinel ms | Historically flagged | WPO ms | WPO gap ms | "
        "WPO ratio | WPO reduction to tie | Uniform candidate ms | Candidate gap ms | "
        "Candidate ratio | Candidate reduction to tie |",
        "|---|---|" + "---:|" * 11,
    ]
    for name in CASES:
        old, spinel = (float(reference[name][field]) for field in ("historical_wpo_ms", "spinel_ms"))
        cells = [name, INPUTS[name], f"{old:.3f}", f"{spinel:.3f}",
                 f"{reference[name]['load_flagged_blocks']}/{HISTORICAL_BLOCKS}"]
        ratios["Old WPO"].append(old / spinel)
        for arm, label in (("wpo", "WPO"), ("experimental", "Uniform candidate")):
            value = medians[name, arm]
            gap, ratio, reduction = gap_metrics(value, spinel)
            ratios[label].append(ratio)
            cells.extend([f"{value:.3f}", f"{gap:+.3f}", f"{ratio:.3f}×", f"{reduction:.2f}%"])
        lines.append("| " + " | ".join(cells) + " |")
    lines.extend(["", "All-nine geometric mean of ratios to archived Spinel (equal input weight): "
                  + "; ".join(f"{label} {geometric_mean(values):.3f}×" for label, values in ratios.items())
                  + "."])
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--capture", type=Path, default=CAPTURE, help="verified Game capture CSV")
    mode.add_argument("--extract-reference", type=Path, metavar="ARCHIVE",
                      help=f"derive the reference CSV from the pinned {ARCHIVE}")
    args = parser.parse_args()
    try:
        if args.extract_reference:
            rows = extract_reference(args.extract_reference)
            writer = csv.writer(sys.stdout, lineterminator="\n")
            writer.writerow(REFERENCE_FIELDS)
            writer.writerows(rows)
        else:
            print(report(args.capture))
    except (OSError, ValueError, KeyError, csv.Error, BadZipFile) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
