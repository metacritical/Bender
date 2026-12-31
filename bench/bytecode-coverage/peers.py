#!/usr/bin/env python3
"""Execute per-definition Bender/SBCL comparisons for a benchmark capture.

Usage: python3 -B bench/bytecode-coverage/peers.py BYTECODE [--out NEW_DIR]

BYTECODE is a directory containing definitions.jsonl, or that file itself.
Default output is BYTECODE/peers. Each input line has a result in peers.jsonl;
summary.json counts definitions by status and benchmark source. Retained batch
sources contain both executable implementations; listing-N.asm is SBCL's native
disassembly of the function actually called. These are generated, domain-limited
function comparisons, not authored program peers, workload runs, or timings.
Successful cases require a real terminating return on both sides with the same
type and value (binary64 bit-for-bit). Errors on both sides never qualify.

AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
import hashlib
from importlib import import_module
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess

translation = import_module("peer-translate")
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BATCH_SIZE = 32
STEP_LIMIT = 65536
KIND = "generated-domain-limited-function"
CREDIT = "AI-authored by OpenAI GPT-6.2 Astra"


def execute(cmd, cwd, stem, timeout):
    env = {**os.environ, "BENDER_NO_PROFILE": "1", "BENDER_JIT": "off",
           "BENDER_NATIVE_EXECUTORS": "0", "BENDER_PROFILE": "0", "LC_ALL": "C"}
    with (cwd / f"{stem}.stdout").open("wb") as out, (cwd / f"{stem}.stderr").open("wb") as err:
        try:
            p = subprocess.run(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                               stdout=out, stderr=err, timeout=timeout)
        except (OSError, subprocess.TimeoutExpired) as e:
            return str(e)
    return f"exit {p.returncode}" if p.returncode else None


def protocol(directory, stem, count, notes, verified):
    samples, errors = {}, {}
    for line in (directory / f"{stem}.stdout").read_text(errors="replace").splitlines():
        fields = line.split()
        if len(fields) == 3 and fields[0] == "V" and stem == "bender":
            verified[int(fields[1])] = int(fields[2])
        elif len(fields) == 3 and fields[0] == "F":
            index = int(fields[1])
            if fields[2].startswith("hex:"):
                reason = bytes.fromhex(fields[2][4:]).decode(errors="replace")
            else:
                reason = fields[2]
            errors[index] = reason
        elif len(fields) == count and fields[0] == "P":
            key = int(fields[1]), int(fields[2])
            if key in samples:
                raise ValueError(f"duplicate {stem} record {key}")
            samples[key] = fields[3].lower()
            if count == 5:
                notes[key] = int(fields[4])
        else:
            raise ValueError(f"unexpected {stem} output: {line[:100]}")
    return samples, errors


def scalar_value(text):
    if text == "nil":
        return {"type": "nil"}
    if text in ("false", "true"):
        return {"type": "boolean", "value": text == "true"}
    if re.fullmatch(r"n:[a-f0-9]{16}", text):
        bits = int(text[2:], 16)
        if (bits >> 52) & 0x7ff == 0x7ff:
            if bits & ((1 << 52) - 1):
                raise ValueError("NaN outside comparison domain")
            return {"type": "number", "value": "-inf" if bits >> 63 else "+inf", "binary64": text[2:]}
        return {"type": "number", "value": struct.unpack(">d", bits.to_bytes(8, "big"))[0],
                "binary64": text[2:]}
    if re.fullmatch(r"(string|keyword|symbol):([0-9a-f]{2})*", text):
        tag, hexbytes = text.split(":")
        return {"type": tag, "bytes": hexbytes}
    raise ValueError("invalid scalar")


def actual_value(text):
    """Decode the bounded prefix tree; one malformed leaf invalidates the comparison."""
    if text is None:
        return {"error": "missing sample"}
    if text.startswith("!"):
        if re.fullmatch(r"![a-z0-9-]+:([0-9a-f]{2})*", text):
            kind, detail = text[1:].split(":")
            return {"error": kind, "detail": bytes.fromhex(detail).decode(errors="replace")}
        return {"error": text[1:]}
    fields = text.split(",")
    tokens = iter(fields)

    def read(depth):
        if depth > 20 or len(fields) > 256:
            raise ValueError("result too large")
        word = next(tokens, "")
        prefix = re.fullmatch(r"(array|parens|brackets)/([0-9]{1,3})", word)
        if not prefix:
            return scalar_value(word)
        values = [read(depth + 1) for _ in range(int(prefix[2]))]
        return ({"type": "array", "values": values} if prefix[1] == "array" else
                {"type": "tuple", "syntax": prefix[1], "values": values})

    try:
        result = read(0)
        if next(tokens, None) is not None:
            raise ValueError("trailing result tokens")
        return result
    except ValueError as err:
        return {"error": str(err), "raw": text[:256]}


def run_batch(directory, entries, bender, sbcl, timeout):
    directory.mkdir()
    with (directory / "oracle.ben").open("w") as ben, (directory / "functions.lisp").open("w") as cl:
        ben.write((HERE / "peer-oracle.ben").read_text() + "\n")
        cl.write((HERE / "peer-runtime.lisp").read_text() + "\n")
        for index, (record, b, l, _) in entries:
            # Emit the handler outside the assembled function. One verifier
            # refusal must not suppress evidence for subsequent functions.
            ben.write(f"(try {b} ([err] (print \"F {index} hex:\" "
                      "(peer-hex (string/bytes (string err))))))\n")
            cl.write(f"(handler-case (progn\n{l})\n"
                     f" (error (e) (format t \"F {index} ~a~%\" (type-of e))))\n")
            record["oracle_source"] = f"{directory.name}/oracle.ben"
            record["peer_source"] = f"{directory.name}/functions.lisp"
            record["peer_function"] = f"generated-peer-{index}"
    commands = {
        "bender": [bender, "oracle.ben"],
        "sbcl": [sbcl, "--noinform", "--no-sysinit", "--no-userinit", "--script", "functions.lisp"],
    }
    with ThreadPoolExecutor(max_workers=2) as pool:
        jobs = {stem: pool.submit(execute, cmd, directory, stem, timeout)
                for stem, cmd in commands.items()}
    steps, samples, errors, broken, verified = {}, {}, {}, {}, {}
    for stem, job in jobs.items():
        failure = job.result()
        if failure:
            broken[stem] = failure
        try:
            samples[stem], errors[stem] = protocol(directory, stem, 5 if stem == "bender" else 4,
                                                   steps, verified)
        except (ValueError, OSError) as exc:
            broken[stem] = str(exc)
            samples[stem], errors[stem] = {}, {}
    for index, (record, _, _, cases) in entries:
        listing = directory / f"listing-{index}.asm"
        asm = listing.read_text(errors="replace") if listing.exists() else ""
        size = re.search(r"; Size: (\d+) bytes", asm)
        if size and int(size[1]) and "disassembly for" in asm:
            record["listing"] = f"{directory.name}/{listing.name}"
            record["native_bytes"] = int(size[1])
        results = []
        for i, argv in enumerate(cases):
            key = index, i
            b, cl = (actual_value(samples[stem].get(key)) for stem in commands)
            ok = "error" not in b and "error" not in cl
            results.append({"inputs": argv, "bender": b, "sbcl": cl,
                            "bender_steps": steps.get(key),
                            "status": ("match" if b == cl else "mismatch") if ok else "failed"})
        record["cases"] = results
        reasons = {stem: failures[index] for stem, failures in errors.items() if index in failures}
        if broken:
            record.update(status="tool-failed", reason=broken)
        elif reasons:
            record.update(status="execution-failed", reason=reasons)
        elif "listing" not in record:
            record.update(status="tool-failed", reason="missing SBCL machine listing")
        elif record.get("raw_words_supplied") and index not in verified:
            record.update(status="tool-failed", reason="missing bytecode word verification")
        elif any(r["status"] == "mismatch" for r in results):
            record["status"] = "mismatch"
        elif any(r["status"] == "failed" for r in results):
            record["status"] = "execution-failed"
        else:
            record["status"] = "matched"
        if index in verified:
            record["raw_word_replay_verified"] = True
            record["verified_word_count"] = verified[index]


def run(definitions, out, bender, sbcl, batch_size=BATCH_SIZE, steps=STEP_LIMIT, timeout=60):
    out.mkdir(parents=True, exist_ok=False)
    rows, batch = [], []
    batch_number = 0
    captured = hashlib.sha256()
    with definitions.open("rb") as fp:
        for line_no, line in enumerate(fp, start=1):
            captured.update(line)
            record = {"line": line_no, "kind": KIND, "status": "refused"}
            rows.append(record)
            try:
                row = json.loads(line)
                if not isinstance(row, dict):
                    raise translation.Refusal("definition must be an object")
                for field in ("id", "source", "name", "arity", "min_arity", "max_arity", "slots",
                              "benchmark", "suite", "prefix", "form_head", "form_location", "def_path"):
                    if field in row:
                        record[field] = row[field]
                if not all(isinstance(row.get(k), str) for k in ("id", "source", "name")):
                    raise translation.Refusal("missing definition identity")
                ben, cl, cases = translation.generate(row, line_no, steps)
                record["raw_words_supplied"] = row.get("words", row.get("bytecode-words")) is not None
            except (ValueError, UnicodeError) as err:
                record["reason"] = str(err)
                continue
            batch.append((line_no, (record, ben, cl, cases)))
            if len(batch) == batch_size:
                run_batch(out / f"batch-{batch_number:04}", batch, bender, sbcl, timeout)
                batch_number += 1
                batch.clear()
    if batch:
        run_batch(out / f"batch-{batch_number:04}", batch, bender, sbcl, timeout)
    sources, benchmarks, counts = defaultdict(Counter), defaultdict(Counter), Counter()
    with (out / "peers.jsonl").open("w") as results:
        for r in rows:
            status, source = r["status"], r.get("source", "(unknown)")
            if not isinstance(source, str):
                source = "(unknown)"
            group = r.get("benchmark", r.get("suite", source))
            sources[source][status] += 1
            benchmarks[group if isinstance(group, str) else source][status] += 1
            counts[status] += 1
            print(json.dumps(r, allow_nan=False), file=results)
    summary = {
        "authorship": CREDIT, "kind": KIND, "input": str(definitions.resolve()),
        "input_sha256": captured.hexdigest(),
        "definitions": len(rows), "statuses": counts, "by_source": sources, "by_benchmark": benchmarks,
        "bender": str(bender), "sbcl": str(sbcl), "bender_step_limit_per_input": steps,
        "sbcl_timeout_seconds_per_input": 0.25, "batch_timeout_seconds": timeout,
        "scope": "All preselected inputs must return identical typed values. No whole-program claim.",
    }
    for key, command in (("bender_version", [bender, "-v"]), ("sbcl_version", [sbcl, "--version"])):
        try:
            summary[key] = subprocess.check_output(command, timeout=5, text=True,
                                                   stderr=subprocess.STDOUT).strip()
        except (OSError, subprocess.SubprocessError) as err:
            summary[key] = str(err)
    (out / "summary.json").write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n")
    return summary


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("bytecode", type=Path, help="capture directory or definitions.jsonl")
    p.add_argument("--out", "--output", type=Path, help="new evidence directory (default: BYTECODE/peers)")
    p.add_argument("--bender", default=os.environ.get("BENDER", str(ROOT / "build/bender")))
    p.add_argument("--sbcl", default=shutil.which("sbcl") or "sbcl")
    args = p.parse_args()
    defs = args.bytecode / "definitions.jsonl" if args.bytecode.is_dir() else args.bytecode
    if not defs.is_file():
        p.error(f"no definition capture: {defs}")
    out = args.out or defs.parent / "peers"
    if out.exists():
        p.error(f"evidence directory already exists: {out}")
    bender, sbcl = (str(Path(shutil.which(path) or path).resolve()) for path in (args.bender, args.sbcl))
    summary = run(defs, out, bender, sbcl)
    print(f"{summary['definitions']} benchmark definitions: {dict(summary['statuses'])}; {out}")
    return int(any(summary["statuses"].get(s) for s in ("mismatch", "tool-failed")))


if __name__ == "__main__":
    raise SystemExit(main())
