#!/usr/bin/env python3
"""Capture normal Bender compiler bytecode for the sources in a benchmark catalog.

AI-authored by OpenAI GPT-6.2 Astra. Run from any directory:

  python3 bench/bytecode-coverage/benchmarks.py --catalog CATALOG --output OUTPUT

CATALOG is {"sources": ["repo/relative/source.ben", ...]}. Optional
--arguments is a JSON object mapping sources to arrays of actual script
arguments; the default is no arguments. A fresh VM compiles each source.

OUTPUT/manifest.json inventories every requested source (including pending
and failed captures). OUTPUT/definitions.jsonl is flushed after each source.
The per-source capture directory has definitions, compiler events, stdout,
stderr, and status.json. Earlier attempts are retained. Use --resume to reuse
matching completed captures, --retry-gaps to redo partial ones on resume.
Exit 1 means some bytecode, source environment, or initializer is missing.

Rows cover each compiled top-level form and every lexical FuncDef. The index
in instructions, words and sourcemap is the real zero-based PC; def_path
indexes successive :defs vectors, form indexes parsed source forms. All raw
words are unsigned 32-bit values. Nonprimitive constants have a type tag;
mutable/native objects are references, not replayable literals. A row's
prefix distinguishes a replayed prefix from preceding skipped workload forms
or failed/skipped initializers. This is static compiler output, not taken-PC
coverage, runtime-generated code, transitive module coverage or AOT output.
"""

import argparse
from collections import Counter
from concurrent.futures import ProcessPoolExecutor, as_completed
import fcntl
import hashlib
import json
import os
from pathlib import Path
import resource
import runpy
import shutil
import signal
import subprocess
import sys
import tempfile
import time


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DUMPER = HERE / "benchmark-dump.ben"
ERROR_EVENTS = {"compile-error", "parse-error", "context-error", "error", "initializer-skipped"}


def driver_prefix(source):
    """Use the checked-in generators' definition prefixes for appended fragments.

    Do not run a timing/build driver. Return the actual Bender text and the path
    of the assembly recipe. Never substitute approximate definitions when a
    recipe's anchors no longer match.
    """
    parity = ROOT / "bench/micro/aot-parity"
    suite = ROOT / "bench/micro/upstream/bender/perf.ben"
    if source == "test/fixtures/panel-lowering-recovery.ben":
        text, separator, _ = (ROOT / "bench/spec-lisp-panel/panel.ben").read_text().partition(
            "(def args (dyn :args))")
        if not separator:
            raise ValueError("panel definition anchor changed")
        return text, "bench/spec-lisp-panel/check_lowering.py"
    if source in ("bench/micro/pi-sum/peer.ben", "bench/micro/pi-sum/driver.ben"):
        driver = ROOT / "bench/micro/pi-sum/run.py"
        return runpy.run_path(str(driver))["extract"]("bender/perf.ben", "(def pisum-vol", "# -----"), str(driver.relative_to(ROOT))
    if not source.startswith("bench/micro/aot-parity/"):
        return "", None
    local = str((ROOT / source).relative_to(parity))
    if local in {"quicksort/census.ben", "quicksort/timing.ben", "array-scan/fixture.ben"}:
        driver = parity / "quicksort/measure.py"
        return runpy.run_path(str(driver))["sources"](), str(driver.relative_to(ROOT))
    if local in {"self-call/frame-peer.ben", "self-call/census.ben"}:
        text = runpy.run_path(str(parity / "self-call/scratch.py"))["bender_fib"]()
        driver = parity / "self-call/frame-integrated.py"
        if local == "self-call/census.ben":
            data = suite.read_text()
            start = data.index("(defn qsort! ")
            text += data[start:data.index("(defn sortperf", start)]
            driver = parity / "self-call/run.py"
        return text, str(driver.relative_to(ROOT))
    if local in {"vector-check.ben", "mandel-panel.ben", "text-probe.ben"}:
        driver = parity / "vector-check.py"
        generators = runpy.run_path(str(driver))
        data = suite.read_text()
        def fragment(start, end):
            return generators["fragment"](data, start, end)
        vector = generators["source"](data)
        if local == "vector-check.ben":
            suffix = (ROOT / source).read_text()
            if not vector.endswith(suffix):
                raise ValueError("vector-check driver no longer appends fragment")
            return vector[:-len(suffix)], str(driver.relative_to(ROOT))
        if local == "mandel-panel.ben":
            suffix = "(main)\n(os/exit 0)\n"
            if not vector.endswith(suffix):
                raise ValueError("mandel-panel driver entry changed")
            return (vector[:-len(suffix)] + fragment("(defn mandelperf ", "# -----"),
                    "bench/micro/aot-parity/mandel-register.py")
        original = fragment("(defn printfd ", "# ----")
        pattern = r'(buffer/push-string buf (string/format "%d %d\n" i (+ i 1)))'
        if original.count(pattern) != 1:
            raise ValueError("text-probe direct-formatter anchor changed")
        direct = original.replace("(defn printfd ", "(defn printfd-direct ").replace(
            pattern, r'(buffer/format buf "%d %d\n" i (+ i 1))')
        return (fragment("(def NITER ", "# ----") + fragment("(defn parseintperf ", "# ----")
                + fragment("(def print-path ", "(defn printfd ") + original + direct,
                "bench/micro/aot-parity/text-probe.py")
    return "", None


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def save(path, value):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(value, ensure_ascii=True, indent=2) + "\n")
    tmp.replace(path)


def read_rows(path, issues):
    if not path.is_file():
        issues.append(f"{path.name}: no output")
        return
    with path.open("rb") as f:
        for n, line in enumerate(f, 1):
            try:
                row = json.loads(line)
                if not isinstance(row, dict):
                    raise ValueError("expected an object")
                yield row
            except (UnicodeError, ValueError) as e:
                issues.append(f"{path.name}:{n}: {e}")


def counts(events):
    return dict(Counter(e["event"] for e in events))


def limits():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    size = 64 * 1024 * 1024
    resource.setrlimit(resource.RLIMIT_FSIZE, (size, size))
    # A declaration can allocate benchmark data before any workload call.
    if sys.platform.startswith("linux"):
        heap = 1024 * 1024 * 1024
        _, hard = resource.getrlimit(resource.RLIMIT_AS)
        resource.setrlimit(resource.RLIMIT_AS, (min(heap, hard) if hard >= 0 else heap, hard))


def capture(source, output, binary, argv, identity, timeout, resume, retry):
    # Only import generators with pure source-producing entry points. Keep any
    # imports from writing back into the measured checkout.
    sys.dont_write_bytecode = True
    prefix, driver = driver_prefix(source)
    identity["prelude"] = hashlib.sha256(prefix.encode()).hexdigest() if driver else None
    # Generated matrix units live directly in their private output directory.
    # Keep their captures in the same tree. AI-authored by OpenAI GPT-6.3 Astra.
    relative = Path(source).relative_to(output) if Path(source).is_absolute() else source
    folder = output / "files" / relative
    folder.mkdir(parents=True, exist_ok=True)
    pointer = folder / "status.json"
    if resume and pointer.is_file():
        old = json.loads(pointer.read_text())
        if old.get("identity") == identity and (not retry or old.get("status") == "ok"):
            if (output / old["capture"] / "definitions.jsonl").is_file():
                return old

    # A killed rerun never destroys the prior capture.
    run = Path(tempfile.mkdtemp(prefix="capture-", dir=folder))
    issues = []
    status = {"source": source, "identity": identity, "arguments": argv,
              "capture": str(run.relative_to(output)), "context_recipe": driver}
    raw = run / "compiler-definitions.jsonl"
    events_file = run / "events.jsonl"
    start = time.monotonic()
    with tempfile.TemporaryDirectory(dir=run, prefix="home-") as home:
        env = {"HOME": home, "TMPDIR": home, "XDG_CACHE_HOME": home,
               "LC_ALL": "C", "PATH": os.defpath, "BENDER_NO_PROFILE": "1",
               "BENDER_PATH": str(ROOT / "lib"), "BENDER_TOOLS": str(ROOT / "tools")}
        if driver:
            prelude = run / "prelude.ben"
            prelude.write_text(prefix)
            env["BENDER_CAPTURE_PRELUDE"] = str(prelude)
        cmd = [binary, DUMPER.relative_to(ROOT), source, raw, events_file, *argv]
        with (run / "stdout.log").open("wb") as stdout, (run / "stderr.log").open("wb") as stderr:
            proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                                    stdout=stdout, stderr=stderr, start_new_session=True,
                                    preexec_fn=limits)
            try:
                proc.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                issues.append(f"timeout ({timeout:g}s)")
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
            status["exit_code"] = proc.returncode
            if proc.returncode:
                issues.append(f"Bender exit {proc.returncode}")
    status["seconds"] = round(time.monotonic() - start, 3)
    events = list(read_rows(events_file, issues))
    if not events or events[-1].get("event") != "end":
        issues.append("compiler did not reach end of source")
    errors = [e for e in events if e["event"] in ERROR_EVENTS]
    status.update(events=counts(events), errors=errors)
    expected = {e["form"] for e in events if e["event"] == "begin"}
    roots, ids, children, prefixes = set(), set(), set(), Counter()
    instructions = 0
    with (run / "definitions.jsonl").open("w") as dest:
        for d in read_rows(raw, issues):
            try:
                n = len(d["instructions"])
                if (len(d["words"]) != n or len(d.get("sourcemap", [None] * n)) != n
                        or any(type(w) is not int or not 0 <= w < 2**32 for w in d["words"])):
                    raise ValueError("invalid instruction words or sourcemap")
                if d["source"] != source or d["id"] in ids or d["form"] not in expected:
                    raise ValueError("misattributed or duplicate definition")
                if not d["def_path"]:
                    roots.add(d["form"])
                children.update(f"{d['id']}/{i}" for i in range(d["children"]))
                for key in ("parent", "compiler_name", "sourcemap", "symbolmap", "form_location"):
                    d.setdefault(key, None)
                json.dump(d, dest, separators=(",", ":"), allow_nan=False)
                dest.write("\n")
                ids.add(d["id"])
                prefixes[d["prefix"]] += 1
                instructions += n
            except (ValueError, KeyError, TypeError) as e:
                issues.append(f"{d.get('id')}: {e}")
    if expected - roots:
        issues.append(f"missing compiled forms: {sorted(expected - roots)}")
    if children - ids:
        issues.append(f"missing child definitions: {sorted(children - ids)}")
    if not issues and not errors:
        raw.unlink()  # all validated compiler rows have been published
    status.update(status="partial" if issues or errors else "ok", issues=issues,
                  forms_seen=len(expected), forms_captured=len(roots), definitions=len(ids),
                  instructions=instructions, definition_prefixes=dict(prefixes))
    save(run / "status.json", status)
    save(pointer, status)
    return status


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--catalog", type=Path, required=True)
    parser.add_argument("--output", "--out", type=Path, required=True)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--arguments", type=Path)
    parser.add_argument("--timeout", type=float, default=10)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--resume", action="store_true")
    parser.add_argument("--retry-gaps", action="store_true")
    args = parser.parse_args()
    if not 1 <= args.jobs <= 8 or not 0 < args.timeout <= 600:
        parser.error("use 1..8 workers and a per-source timeout in (0, 600] seconds")
    if args.retry_gaps and not args.resume:
        parser.error("--retry-gaps requires --resume")
    catalog = json.loads(args.catalog.read_text())
    sources = catalog["sources"]
    if not isinstance(sources, list) or len(sources) != len(set(sources)):
        parser.error("sources must be a list of distinct repository-relative paths")
    for source in sources:
        path = Path(source)
        if path.is_absolute() or ".." in path.parts or str(path) != source or path.suffix != ".ben":
            parser.error(f"invalid Bender source path: {source!r}")
    arguments = json.loads(args.arguments.read_text()) if args.arguments else {}
    for source, argv in arguments.items():
        if source not in sources or not isinstance(argv, list) or not all(isinstance(a, str) for a in argv):
            parser.error(f"invalid argument vector for {source}")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    binary = args.bender.resolve()
    version = subprocess.check_output([binary, "-v"], cwd=ROOT, text=True, timeout=10).strip()
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    compiled = {p.name: digest(p) for p in [binary, DUMPER, HERE / "benchmarks.py",
                                              ROOT / "tools/doc-search.ben"]}

    manifest = {"schema": 1, "catalog": str(args.catalog.resolve()), "catalog_sha256": digest(args.catalog),
                "revision": revision, "bender": str(binary), "version": version, "sha256": compiled,
                "scope": "Per-form compiler output and lexical children; macro/import/definition "
                         "initializers evaluated. Other workload forms compiled but not run. "
                         "Row prefix records preceding skipped forms or incomplete initialization.",
                "pc": "instructions[i], words[i], sourcemap[i] correspond to PC i (zero-based)",
                "sources": {s: {"source": s, "status": "pending"} for s in sources}}
    statuses = manifest["sources"]
    def checkpoint():
        manifest["summary"] = dict(Counter(s["status"] for s in statuses.values()))
        for key in ("forms_seen", "forms_captured", "definitions", "instructions"):
            manifest["summary"][key] = sum(s.get(key, 0) for s in statuses.values())
        save(output / "manifest.json", manifest)

    with (output / ".lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        with (output / "definitions.jsonl").open("wb") as aggregate, ProcessPoolExecutor(args.jobs) as pool:
            checkpoint()
            work = {}
            for source in sources:
                try:
                    argv = arguments.get(source, [])
                    identity = {"source": digest(ROOT / source), "revision": revision,
                                "tools": compiled, "args": argv, "timeout": args.timeout}
                    task = pool.submit(capture, source, output, binary, argv, identity,
                                       args.timeout, args.resume, args.retry_gaps)
                    work[task] = source
                except OSError as e:
                    statuses[source] = {"source": source, "status": "failed", "issues": [str(e)]}
            for task in as_completed(work):
                source = work[task]
                try:
                    result = task.result()
                    with (output / result["capture"] / "definitions.jsonl").open("rb") as src:
                        shutil.copyfileobj(src, aggregate)
                    aggregate.flush()
                    statuses[source] = result
                except Exception as e:
                    statuses[source] = {"source": source, "status": "failed", "issues": [repr(e)]}
                checkpoint()
            checkpoint()
    summary = manifest["summary"]
    print(json.dumps(summary, sort_keys=True))
    return int(bool(summary.get("failed") or summary.get("partial")))


if __name__ == "__main__":
    raise SystemExit(main())
