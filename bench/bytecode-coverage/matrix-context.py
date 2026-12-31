"""Compile matrix driver variants with their historical scalar definitions.

Keep these generated units separate from static counts for tracked sources.
No native module or timing driver runs. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import runpy
import subprocess
import sys

import benchmarks as capture

MICRO = capture.ROOT / "bench/micro"
PARITY = MICRO / "aot-parity"
INDEX = MICRO / "matrix-index"
BASE = "786569ef443e4755adf7c61cf314dba36c5d49e2"
HASHES = {"canonical": "000c61e0c4535d7551d6e9637c83edfd1243a2e7e78c337f35bcb705886c5aca",
          "row": "0c04f77224b630d04f84b873491c4903778beab93483b717e03fd4bc6eb0bae2"}


def units(out):
    sys.path.insert(0, str(PARITY))
    import normal
    import normal_check
    import small
    import small_check
    import small_diag

    harness = runpy.run_path(str(INDEX / "build.py"))["harness"]
    canonical, row = out / "canonical.ben", out / "row.ben"
    canonical.write_bytes(subprocess.check_output(
        ["git", "show", f"{BASE}:bench/micro/upstream/bender/perf.ben"], cwd=capture.ROOT))
    row.write_bytes(subprocess.check_output(["patch", "-s", "-f", "-F", "0", "-o", "-",
                                             canonical, small_check.ROW_OFFSETS], cwd=out))
    for path in (canonical, row):
        if capture.digest(path) != HASHES[path.stem]:
            raise ValueError(f"historical matrix source mismatch: {path}")
        for instrument in (False, True):
            yield f"index-{path.stem}-{int(instrument)}", INDEX / "exact.ben", harness(path, instrument)
        for small_port in (False, True):
            source = path.read_text()
            if small_port:
                source = small.transform(source)
            yield (f"small-{path.stem}-{int(small_port)}", PARITY / "small-exact.ben",
                   small_check.instrument(small_check.helpers(source)))
    yield "normal", PARITY / "normal-check.ben", normal_check.guards(canonical.read_text())
    fair = PARITY / "small-fair.ben"
    yield "fair", fair, (PARITY / "small.ben").read_text() + "\n" + fair.read_text()
    candidate = small.transform(row.read_text())
    yield "phases", PARITY / "small-diag.ben", small_diag.phase_source(small_check.helpers(candidate))
    calls = PARITY / "matrix-calls.ben"
    expected = json.loads(calls.with_suffix(".json").read_text())["reference"]["matrix_statistics"]
    timer = calls.read_text().replace("MATRIX_EXPECTED_RESULT", repr(expected))
    yield "calls", calls, small_check.helpers(normal.transform(candidate)) + timer


def fragment_lines(path, text):
    """Map driver line numbers back to the checked-in fragment, excluding helpers."""
    fragment = path.read_text()
    if path.name == "matrix-calls.ben":
        if fragment.count("MATRIX_EXPECTED_RESULT") != 1:
            raise ValueError("matrix timer marker changed")
        expected = json.loads(path.with_suffix(".json").read_text())["reference"]["matrix_statistics"]
        fragment = fragment.replace("MATRIX_EXPECTED_RESULT", repr(expected))
    before, marker, after = fragment.partition("# MATRIX_HELPERS\n")
    if marker:
        if not text.startswith(before) or not text.endswith(after):
            raise ValueError(f"instrumentation changed: {path}")
        head = before.count("\n")
        start = text[:-len(after)].count("\n") + 1
        return {**{i: i for i in range(1, head + 1)},
                **{start + i: head + 2 + i for i in range(len(after.splitlines()))}}
    if not text.endswith(fragment):
        raise ValueError(f"driver suffix changed: {path}")
    shift = text[:-len(fragment)].count("\n")
    return {shift + i: i for i in range(1, len(fragment.splitlines()) + 1)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    out = parser.parse_args().out.resolve()
    out.mkdir(parents=True)
    binary = capture.ROOT / "build/bender"
    version = subprocess.check_output([binary, "-v"], text=True).strip()
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=capture.ROOT, text=True).strip()
    if revision[:9] not in version:
        raise ValueError("rebuild the current Bender revision")
    receipt = json.loads((PARITY / "matrix-calls.json").read_text())
    report = dict(version=version, revision=revision, scalar_base=BASE, hashes=HASHES,
                  matrix_expected_result=receipt["reference"]["matrix_statistics"], units={})
    for name, fragment, source in units(out):
        path = out / f"{name}.ben"
        path.write_text(source)
        lines = fragment_lines(fragment, source)
        identity = dict(source=capture.digest(path), binary=capture.digest(binary), revision=revision)
        status = capture.capture(str(path), out, binary, [], identity, 15, False, False)
        folder = out / status["capture"]
        events = list(map(json.loads, (folder / "events.jsonl").read_text().splitlines()))
        expected = {e["form"] for e in events if e["event"] == "begin"
                    and (e.get("location") or [None])[0] in lines}
        definitions = list(map(json.loads, (folder / "definitions.jsonl").read_text().splitlines()))
        selected = [d for d in definitions if d["form"] in expected]
        missing = expected - {d["form"] for d in selected if not d["def_path"]}
        row = report["units"][name] = dict(fragment=str(fragment.relative_to(capture.ROOT)),
            capture=status["capture"], status=status["status"], driver_sha256=identity["source"],
            fragment_lines=lines, forms=len(expected), missing=sorted(missing),
            definitions=len(selected), instructions=sum(len(d["words"]) for d in selected),
            prefixes=dict(Counter(d["prefix"] for d in selected)))
        (folder / "fragment.jsonl").write_text("".join(json.dumps(d) + "\n" for d in selected))
        capture.save(out / "report.json", report)
        print(name, row["status"], len(expected), "forms, missing", sorted(missing))
        if not expected or missing or status["issues"]:
            raise ValueError(f"{name}: incomplete compilation; see {folder}")


if __name__ == "__main__":
    main()
