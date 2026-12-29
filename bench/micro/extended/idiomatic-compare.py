"""AI-authored VM/native comparison of the extended Bender benchmark pairs."""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shlex
import signal
import subprocess
import sys
import tempfile


BENCH_ENV = {
    "BENDER_NO_PROFILE": "1",
    "BENDER_LANES": "0",
    "BENDER_NUM_THREADS": "1",
    "BENDER_JIT": "off",
    "LC_ALL": "C",
}
# The emitter prints these successful initialization messages even without
# debug mode. Other stderr (including inert-runtime and registration failures)
# invalidates the run.
NATIVE_INIT = re.compile(
    rb"native_init: (?:registered [0-9]+ wrappers|[0-9]+ ffi aliases installable|"
    rb"[0-9]+ imported-module kernels linkable|available [0-9]+ frame executors)"
)


def verify(actual, expected, comparator, tolerance):
    # Compare bytes directly: newline/encoding normalization can hide bad output.
    if comparator in ("exact", "exact-or-md5-lines") and actual == expected:
        return True
    if comparator in ("md5-lines", "exact-or-md5-lines"):
        raw_lines = actual.split(b"\n")
        if raw_lines[-1] == b"":
            raw_lines.pop()
        return len(raw_lines) == 2 and [
            hashlib.md5(line).hexdigest().encode("ascii") for line in raw_lines
        ] == expected.splitlines()
    if comparator == "numeric":
        try:
            got = [float(token) for token in actual.split()]
            want = [float(token) for token in expected.split()]
        except ValueError:
            return False
        return bool(want) and len(got) == len(want) and all(
            math.isfinite(a) and math.isfinite(e) and abs(a - e) <= tolerance
            for a, e in zip(got, want)
        )
    return False


def manifest_rows(ext, size, requested):
    manifest = json.loads((ext / "manifest.json").read_text())
    benchmarks = manifest["benchmarks"]
    names = requested or list(benchmarks)
    if not names or len(set(names)) != len(names):
        raise ValueError("select one or more distinct benchmarks")
    for name in names:
        if name not in benchmarks:
            raise ValueError(f"unknown benchmark: {name}")
        entries = [entry for entry in manifest["entries"]
                   if entry["lang"] == "bender" and entry["benchmark"] == name]
        if len(entries) != 1:
            raise ValueError(f"{name}: expected exactly one Bender manifest entry")
        entry = entries[0]
        benchmark = benchmarks[name]
        args = benchmark[size]
        if not isinstance(args, list) or not all(isinstance(arg, str) for arg in args):
            raise ValueError(f"{name}: {size} arguments must be a list of strings")
        comparator = entry.get("check_override") or benchmark["cmp"]
        if comparator not in ("exact", "md5-lines", "exact-or-md5-lines", "numeric"):
            raise ValueError(f"{name}: unsupported comparator {comparator!r}")
        tolerance = benchmark.get("tol", 1e-9)
        if comparator == "numeric" and (not math.isfinite(tolerance) or tolerance < 0):
            raise ValueError(f"{name}: invalid numeric tolerance")
        oracle = ext / benchmark["expected"][size]
        expected = oracle.read_bytes()
        if not expected:
            raise ValueError(f"{name}: empty oracle {oracle}")
        source = Path(entry["srcs"].format(src=ext / entry["src_dir"]))
        idiomatic = source.with_name(f"{source.stem}-idiomatic{source.suffix}")
        for path in (source, idiomatic):
            if not path.is_file():
                raise ValueError(f"{name}: missing source {path}")
        yield name, entry, args, oracle, expected, comparator, tolerance, (source, idiomatic)


def run_logged(cmd, cwd, env, log):
    log.with_suffix(".cmd.json").write_text(json.dumps({"argv": cmd, "cwd": str(cwd)}) + "\n")
    stdout = log.with_suffix(".stdout")
    stderr = log.with_suffix(".stderr")
    with stdout.open("wb") as out, stderr.open("wb") as err:
        with subprocess.Popen(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                              stdout=out, stderr=err, start_new_session=True) as process:
            try:
                status = process.wait()
            except KeyboardInterrupt:
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                raise
    if status != 0:
        raise ValueError(f"{log.name} failed (exit {status}); see {stdout} and {stderr}")
    return stdout, stderr


def counter(path, label, stats):
    values = re.findall(rf"^[ \t]*([0-9]+)[ \t]+{label}[ \t]*$", stats, re.MULTILINE)
    if len(values) != 1 or int(values[0]) <= 0:
        raise ValueError(f"{path}: missing or invalid {label}")
    return int(values[0])


def timing_tool():
    if sys.platform != "darwin":
        raise ValueError("live comparison requires macOS /usr/bin/time -l with retired instructions and peak RSS")
    return "/usr/bin/time"


def compare(repo, size, names, logs):
    timer = timing_tool()
    ext = repo / "bench/micro/extended"
    bender = repo / "build/bender"
    if not bender.is_file() or not os.access(bender, os.X_OK):
        raise ValueError(f"{bender} is missing or not executable")
    stamp = repo / "build/.native-executors-mode"
    if stamp.is_file() and stamp.read_text().startswith("disabled"):
        raise ValueError("native executors disabled; rebuild with make -j4 NATIVE_EXECUTORS=1")
    rows = list(manifest_rows(ext, size, names))
    # Ignore inherited Bender knobs that could switch tiers or instrumentation.
    clean_env = {k: value for k, value in os.environ.items() if not k.startswith("BENDER_")}
    results = []
    for name, entry, args, oracle, expected, comparator, tolerance, sources in rows:
        overrides = {**entry["env"], **BENCH_ENV}
        env = {**clean_env, **overrides}
        build_env = {**env, "BENDER_TOOLS": str(repo / "tools"), "BENDER_EXEC_DEBUG": "1"}
        for source in sources:
            with tempfile.TemporaryDirectory(prefix="idiomatic-build-") as temp:
                scratch = Path(temp)
                binary = scratch / "app"
                build_cmd = [str(bender), "--aot", str(source), "--native",
                             "--no-auto-pgo", "--no-jit", "-o", str(binary)]
                run_logged(build_cmd, repo, build_env, logs / f"{source.stem}-build")
                if not binary.is_file() or not os.access(binary, os.X_OK):
                    raise ValueError(f"{source.stem}-build: missing executable {binary}")
                cwd = Path(entry["cwd"].format(ext=ext, out=scratch, src=source.parent))
                for mode, command in (("native", [str(binary)]),
                                      ("vm", [str(bender), "--no-jit", str(source)])):
                    log = logs / f"{source.stem}-{mode}"
                    timing = log.with_suffix(".time")
                    cmd = [timer, "-l", "-o", str(timing), *command, *args]
                    stdout, stderr = run_logged(cmd, cwd, env, log)
                    diagnostics = stderr.read_bytes().splitlines()
                    if diagnostics and (mode != "native" or not all(
                            NATIVE_INIT.fullmatch(line) for line in diagnostics)):
                        raise ValueError(f"{log.name}: unexpected stderr; see {stderr}")
                    if not verify(stdout.read_bytes(), expected, comparator, tolerance):
                        raise ValueError(f"{stdout}: output does not match {oracle} ({comparator})")
                    stats = timing.read_text()
                    insns = counter(timing, "instructions retired", stats)
                    rss = counter(timing, "maximum resident set size", stats)
                    results.append((name, source.stem, mode, shlex.join(args), insns, rss))
    return results


def interrupted(signum, _frame):
    raise KeyboardInterrupt(signum)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("size", nargs="?", choices=["bench", "check"], default="bench")
    parser.add_argument("names", nargs="*", metavar="benchmark")
    parser.add_argument("--log-dir", type=Path, help="new directory for retained logs")
    opts = parser.parse_intermixed_args(argv)
    try:
        if opts.log_dir is None:
            logs = Path(tempfile.mkdtemp(prefix=f"idiomatic-{opts.size}-"))
        else:
            logs = opts.log_dir.resolve()
            logs.mkdir(parents=True)
        print(f"Logs: {logs}", file=sys.stderr)
        results = compare(opts.repo.resolve(), opts.size, opts.names, logs)
        summary = "benchmark\tsource\tmode\targs\tinstructions\trss_bytes\n"
        summary += "".join("\t".join(map(str, row)) + "\n" for row in results)
        (logs / "results.tsv").write_text(summary)
        print(summary, end="")
    except (KeyError, OSError, TypeError, ValueError) as err:
        print(f"idiomatic-compare: {err}", file=sys.stderr)
        return 1
    except KeyboardInterrupt as err:
        print("idiomatic-compare: interrupted", file=sys.stderr)
        return 128 + (err.args[0] if err.args else signal.SIGINT)
    return 0


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, interrupted)
    sys.exit(main())
