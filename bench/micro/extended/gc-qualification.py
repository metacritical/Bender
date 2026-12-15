"""AI-authored macOS paired GC and process qualification, with separate receipts."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import runpy
import signal
import subprocess
import tempfile


EXT = Path(__file__).resolve().parent
ROOT = EXT.parents[2]
PAIR = runpy.run_path(str(EXT / "idiomatic-compare.py"))
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "LLVM_PROFILE_"))}
ENV.update(LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
           VECLIB_MAXIMUM_THREADS="1", OMP_NUM_THREADS="1")
STATS = ("majors", "minors", "fiber-minors", "promoted-bytes", "tenured",
         "old-blocks", "rem-peak", "rem-sticky", "minor-marked")
REPORT = """(let [s (gcstats)]
  (eprint "GCSTATS " (string/join
    (map (fn [k] (string k "=" (math/round (get s k 0)))) [%s]) " ")))""" % (
    " ".join(":" + key for key in STATS))
MICRO = ("recursion_fibonacci", "parse_integers", "userfunc_mandelbrot", "recursion_quicksort",
         "iteration_pi_sum", "matrix_statistics", "matrix_multiply", "print_to_file",
         "matrix_statistics_loops")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def provenance(repo):
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=repo, text=True).strip()
    require(not git("status", "--porcelain"), f"dirty checkout: {repo}")
    build = repo / "build"
    require((build / ".native-executors-mode").read_text().strip() == "enabled",
            f"{repo}: build with NATIVE_EXECUTORS=1")
    return {"repo": str(repo), "revision": git("rev-parse", "HEAD"),
            **{name: hashlib.sha256((build / name).read_bytes()).hexdigest()
               for name in ("bender", "libbender.a")}}


def execute(cmd, cwd, env, log, timed=True):
    timing = log.with_suffix(".time")
    if timed:
        cmd = ["/usr/bin/time", "-l", "-o", timing, *cmd]
    log.with_suffix(".cmd").write_text(json.dumps([str(cwd), *map(str, cmd)]) + "\n")
    with (log.with_suffix(".out").open("wb") as out, log.with_suffix(".err").open("wb") as err,
          subprocess.Popen(cmd, env=env, cwd=cwd, stdin=subprocess.DEVNULL, stdout=out,
                           stderr=err, start_new_session=True) as proc):
        try:
            status = proc.wait(timeout=600)
        except (KeyboardInterrupt, subprocess.TimeoutExpired):
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            raise
    require(status == 0, f"{log}: exit {status}")
    if timed:
        stats = timing.read_text()
        metrics = {k: PAIR["counter"](timing, label, stats) for k, label in
                   [("ins", "instructions retired"), ("rss", "maximum resident set size")]}
        return log.with_suffix(".out").read_bytes(), log.with_suffix(".err").read_bytes(), metrics


def panel(size):
    for name, entry, args, _, expected, comparator, tol, sources in PAIR["manifest_rows"](EXT, size, []):
        variants = [sources[0]]
        if name in ("binarytrees", "merkletrees", "lru", "nbody"):
            variants.append(sources[0].with_name(name + "-records.ben"))
        for src in variants:
            text = src.read_text()
            exit_call = "(os/exit (do (main) 0))"
            require(text.count(exit_call) == 1, f"unrecognized main in {src}")
            body = text.replace(exit_call, "(do (main) " + REPORT + " (os/exit 0))")
            yield src.stem, body, args, entry, (expected, comparator, tol)
    text = (EXT.parent / "upstream/bender/perf.ben").read_text()
    prefix, main = text.split("(defn main [&]")
    rows = [line.strip() for line in main.splitlines() if line.strip().startswith("(timeit ")]
    require(len(rows) == len(MICRO), "microbenchmark inventory changed")
    for i, (name, line) in enumerate(zip(MICRO, rows)):
        require(line.startswith(f'(timeit "{name}" '), "microbenchmark order changed")
        if i == len(rows) - 1:
            line = line[:-1]  # closing parenthesis of the original main
        require(line.count("(") == line.count(")"), f"unexpected timeit form: {name}")
        body = prefix + "(defn main [&]\n  " + line + ")\n(main)\n" + REPORT + "\n(os/exit 0)\n"
        yield "perf-" + name, body, [], {"cwd": "{out}", "env": {}}, None


def micro_result(name, out, check):
    key = name.removeprefix("perf-")
    lines = out.decode().splitlines()
    require(len(lines) == 2 and re.fullmatch(rf"bender,{key},\d+\.\d+", lines[0])
            and lines[1].startswith(f"check,{key},"), f"{name}: incomplete timed output")
    values = lines[1].split(",", 2)[2].split(";")
    require(len(values) == (2 if key == "matrix_statistics" else 1)
            and all(math.isfinite(float(x)) for x in values), f"{name}: invalid check")
    known = {"recursion_fibonacci": "6765", "userfunc_mandelbrot": "14791",
             "iteration_pi_sum": "1.6448340718480652", "print_to_file": "100000"}
    if key in known:
        require(values == [known[key]], f"{name}: wrong result")
    if key == "print_to_file":
        expected = b"".join(f"{i} {i+1}\n".encode() for i in range(1, 100001))
        require(check.read_bytes() == expected, f"{name}: print bytes differ")
    return values


def workload(repo, row, mode, work, log):
    name, body, args, entry, oracle = row
    env = {**ENV, **entry["env"], **PAIR["BENCH_ENV"], "BENDER_TOOLS": str(repo / "tools")}
    compiler = repo / "build/bender"
    source = work / (name + ".ben")
    source.write_text(body)
    if mode == "native":
        binary = work / "app"
        execute([compiler, "--aot", source, "--native", "--no-auto-pgo", "--no-jit", "-o", binary],
                repo, env, log.with_name(log.name + "-build"), timed=False)
        cmd = [binary]
    else:
        cmd = [compiler, "--no-jit", source]
    cwd = Path(entry["cwd"].format(ext=EXT, out=work, src=work))
    check = work / "print-check"
    if not oracle:
        env["BENDER_MICRO_CHECK_FILE"] = str(check)
    out, err, metrics = execute([*cmd, *args], cwd, env, log)
    messages = [line for line in err.splitlines()
                if mode != "native" or not PAIR["NATIVE_INIT"].fullmatch(line)]
    require(len(messages) == 1 and messages[0].startswith(b"GCSTATS "), f"{log}: unexpected stderr")
    pairs = messages[0].decode().split()[1:]
    counts = {k: int(v) for k, v in (pair.split("=") for pair in pairs)}
    require(tuple(counts) == STATS and len(pairs) == len(STATS) and min(counts.values()) >= 0,
            f"{log}: invalid gcstats")
    metrics["gc"] = counts
    if oracle:
        require(PAIR["verify"](out, *oracle), f"{log}: manifest mismatch")
    else:
        metrics["check"] = micro_result(name, out, check)
    return metrics


def processes():
    for n in (100000, 200000, 400000):
        yield f"rss-flat-{n}", ["bench/results/pid-review-gates/rss-flat.ben", str(n)], None, [
            rf"^n={n} registered=1 pid_live=1 lane_majors=(?:[2-9]|[1-9]\d+) spawn_all_ms=\d+$"]
    yield "spawn-exit-200k", ["bench/spawn-exit-scaling.ben", "200000", "20000"], None, [
        r"^  live=200000 ", r"^  killed=200000 ", r"^done$"]
    for lanes in ("0", "11"):
        yield "wave-1m-lanes" + lanes, ["bench/wave.ben", "1000000"], lanes, [
            r"^procs=1000000 result=1000000 spawn=\d+ms wave=\d+ms total=\d+ms$"]
    yield "density-1m", ["test/lanes-1m-regression.ben"], None, [
        r"^lanes-1m-regression: all assertions passed$", r"^lanes-1m-regression: clean shutdown reached$"]


def process_case(repo, row, log):
    _, args, lanes, patterns = row
    env = dict(ENV, BENDER_GC_MAJOR_LOG="1")
    if lanes is not None:
        env["BENDER_LANES"] = lanes
    out, err, metrics = execute([repo / "build/bender", "--no-jit", *args], ROOT, env, log)
    text = out.decode() + "\n" + err.decode()
    require(all(len(re.findall(p, text, re.M)) == 1 for p in patterns), f"{log}: missing process witness")
    metrics["majors"] = len(re.findall(r"^\[gc-major\]", text, re.M))
    require(metrics["majors"] > 0, f"{log}: missing major log")
    return metrics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--size", choices=["bench", "check"], default="bench")
    parser.add_argument("--processes", action="store_true")
    parser.add_argument("--only", nargs="+")
    args = parser.parse_args()
    args.out = args.out.resolve()  # time -o runs in the workload's working directory
    repos = {"base": args.base.resolve(), "tip": ROOT}
    receipt = {label: provenance(repo) for label, repo in repos.items()}
    rows = list(processes() if args.processes else panel(args.size))
    if args.only:
        rows = [r for r in rows if r[0] in args.only]
        require(len(rows) == len(args.only), "unknown or duplicate case")
    require(rows, "empty matrix")
    args.out.mkdir(parents=True)
    receipt["kind"] = "processes" if args.processes else args.size
    (args.out / "builds.json").write_text(json.dumps(receipt, indent=2))
    results = []
    for row in rows:
        name = row[0]
        for mode in (["process"] if args.processes else ["native", "vm"]):
            result = {}
            for label, repo in repos.items():
                log = args.out / f"{name}-{mode}-{label}"
                if args.processes:
                    result[label] = process_case(repo, row, log)
                else:
                    with tempfile.TemporaryDirectory(prefix="gc-pair-") as d:
                        result[label] = workload(repo, row, mode, Path(d), log)
            a, b = result["base"], result["tip"]
            require(a.get("check") == b.get("check"), f"{name}: micro result mismatch")
            print(name, mode, "instruction, RSS ratios:", *(f"{b[k]/a[k]:.5f}" for k in ("ins", "rss")),
                  flush=True)
            results.append((name, mode, result))
    require(all(provenance(repo) == receipt[label] for label, repo in repos.items()), "build changed")
    (args.out / "results.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
