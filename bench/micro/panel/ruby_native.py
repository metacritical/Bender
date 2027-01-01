"""AI-authored matched whole-process companion for the Natalie blog workloads."""
import math
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess
import tempfile
import time

import bender_modes
import langs
import measure


SUITE = "ruby-native"
PEERS = ("cruby", "cruby-yjit", "natalie", "clojurenative")
OTHER_PEERS = ("c", "rust", "julia", "go", "python", "javascript", "bun", "deno")
COMPILER_PEERS = ("natalie", "clojurenative")
BENDER_MODES = (
    "bender-interp", "bender-jit", "bender-loop-jit", "bender-aot-native", "bender-aot-native-jit",
)
CASES = {
    "hello": ([], "hello\n"),
    "primes-1": (["primes", "1"], "148933\n"),
    "primes-12": (["primes", "12"], "148933\n"),
    "fib-1": (["fib", "1"], "19968960\n"),
    "fib-12": (["fib", "12"], "19968960\n"),
}


def capture(argv, env, cwd, timeout):
    """Measure the fresh process without the stock panel's 10 ms wait4 polling."""
    child_env = dict(os.environ, **measure.SINGLE_THREAD_ENV)
    child_env.update(env)
    child_env = {key: value for key, value in child_env.items() if value is not None}
    start = time.perf_counter_ns()
    try:
        proc = subprocess.run(argv, env=child_env, cwd=cwd, stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=timeout, check=False)
        elapsed = (time.perf_counter_ns() - start) / 1e6
        return {"rc": proc.returncode, "ms": elapsed,
                "stdout": proc.stdout.decode("utf-8", errors="replace"),
                "stderr": proc.stderr.decode("utf-8", errors="replace")}
    except (OSError, subprocess.TimeoutExpired) as exc:
        return {"rc": None, "ms": None, "stdout": "", "stderr": str(exc)}


def executable(variable, *names):
    override = os.environ.get(variable)
    for name in (override,) if override else names:
        if path := shutil.which(name):
            return os.path.abspath(path)
    raise langs.Skip(f'{override or " / ".join(names)} not executable (set {variable})')


def tool_setup(ctx, name):
    if name in BENDER_MODES:
        bender = Path(ctx.repo) / "build/bender"
        if not bender.is_file():
            raise langs.BuildError("build/bender is missing")
        env = bender_modes.run_env(name)
        env.update(BENDER_NO_PROFILE="1", BENDER_PROFILE=None, BENDER_AUTO_PGO=None)
        kind = bender_modes.VARIANTS[name]["kind"]
        if kind == "interp":
            return [str(bender), *bender_modes.interp_prefix(name)], [str(bender), "-v"], env, "ben", None
        return [], [str(bender), "-v"], env, "ben", (
            str(bender), "--aot", *bender_modes.aot_flags(name),
        )
    if name in ("cruby", "cruby-yjit"):
        ruby = executable("RUBY_BIN", "ruby")
        yjit = name == "cruby-yjit"
        run = [ruby, "--yjit" if yjit else "--disable-yjit"]
        witness = f'RUBY_ENGINE == "ruby" && !!(defined?(RubyVM::YJIT) && RubyVM::YJIT.enabled?) == {str(yjit).lower()}'
        return run, [*run, "-e", f"abort unless {witness}; puts RUBY_DESCRIPTION"], {
            "RUBYOPT": None, "RUBYLIB": None,
        }, "rb", None
    if name == "natalie":
        natalie = executable("NATALIE_BIN", "natalie")
        return [], [natalie, "--version"], {"RUBYOPT": None, "RUBYLIB": None}, "rb", (natalie, "-c")
    if name in OTHER_PEERS:
        tools = {
            "c": ("CC", "cc", "c", ["-O2", "-pthread", "-o"], []),
            "rust": ("RUSTC", "rustc", "rs", ["-O", "-o"], []),
            "go": ("GO_BIN", "go", "go", ["build", "-o"], []),
            "python": ("PYTHON_BIN", "python3", "py", None, []),
            "julia": ("JULIA_BIN", "julia", "jl", None, ["--startup-file=no"]),
            "javascript": ("NODE_BIN", "node", "js", None, []),
            "bun": ("BUN_BIN", "bun", "js", None, ["run"]),
            "deno": ("DENO_BIN", "deno", "js", None, ["run", "--no-prompt"]),
        }
        variable, tool, suffix, compiler, flags = tools[name]
        exe = executable(variable, tool)
        return [exe, *flags], [exe, "version" if name == "go" else "--version"], {}, suffix, (
            tuple([exe, *compiler]) if compiler is not None else None)
    clojure = executable("CLOJURENATIVE_BIN", "clojurenative", "jank")
    return [clojure, "run"], [clojure, "print-binary-version"], {}, "jank", None


def setup(ctx, name, sources, directory, arm):
    run, version, env, suffix, compiler = tool_setup(ctx, name)
    probe = capture(version, env, directory, 30)
    if probe["rc"] != 0 or not probe["stdout"].strip():
        raise langs.BuildError(f"version/mode probe failed (rc={probe['rc']}): {probe['stderr'][-300:]}")
    arm.update(version=probe["stdout"].strip(), env=env)
    templates = {}
    for program in ("hello", "work"):
        source = sources / f"{program}.{suffix}"
        if name == "deno":
            staged = directory / f"{program}.cjs"
            shutil.copyfile(source, staged)
            templates[program] = [*run, f"--allow-read={directory}", str(staged)]
            continue
        source = str(source)
        if compiler is None:
            templates[program] = [*run, source]
            continue
        binary = str(directory / program)
        if suffix != "ben":
            argv = [*compiler, binary, source]
        else:
            bender, aot, *flags = compiler
            argv = [bender, aot, source, *flags, "-o", binary]
            if os.getenv("BENCH_OPTIMIZED_BACKEND") and "--native" in flags:
                argv = bender_modes.optimized_command(bender, source, binary,
                                                      CASES["primes-1" if program == "work" else "hello"][0])
        result = capture(argv, env, directory, 600)
        log = directory / f"{program}-build.log"
        log.write_text(result.pop("stdout") + result.pop("stderr"))
        arm["builds"][program] = dict(result, argv=argv, log=str(log))
        if result["rc"] != 0 or not os.access(binary, os.X_OK):
            raise langs.BuildError(f"{program} AOT build failed (rc={result['rc']}); see {log}")
        templates[program] = [binary]
    for row, (args, _) in CASES.items():
        base = templates["work" if args else "hello"]
        if suffix == "jl" and args:
            base = [*base[:-1], "--threads", args[1], base[-1]]
        arm["commands"][row] = base + (["--"] if suffix == "jank" and args else []) + args


def peer_program(tool, source, directory):
    """Prepare one optional native peer program; include an offline build receipt."""
    run, _, env, suffix, compiler = tool
    if suffix == "jank":
        return [*run, str(source), "--"], None
    if compiler is None:
        return [*run, str(source)], None
    binary = directory / "app"
    argv = [*compiler, str(binary), str(source)]
    result = capture(argv, env, directory, 600)
    log = directory / "build.log"
    log.write_text(result.pop("stdout") + result.pop("stderr"))
    result.update(argv=argv, log=str(log), ok=result["rc"] == 0 and os.access(binary, os.X_OK))
    return [str(binary)], result


def accepted(sample, expected):
    elapsed = sample["ms"]
    return (sample["rc"] == 0 and sample["stdout"] == expected and elapsed is not None
            and math.isfinite(elapsed) and elapsed > 0)


def verified_samples(result):
    rows = {row: {} for row in CASES}
    for name, arm in result["arms"].items():
        for row, (_, expected) in CASES.items():
            samples = arm["samples"].get(row, [])
            warmup = arm["warmups"].get(row)
            if (len(samples) == result["blocks"]
                    and [sample["block"] for sample in samples] == list(range(result["blocks"]))
                    and (result["smoke"] or (warmup and accepted(warmup, expected)))
                    and all(accepted(sample, expected) for sample in samples)):
                rows[row][name] = [sample["ms"] for sample in samples]
    return rows


def publishable(result, *, require_native_peer=False):
    if result["smoke"] or result["blocks"] < 2:
        return False
    rows = verified_samples(result).values()
    peers = COMPILER_PEERS if require_native_peer else (*PEERS, *OTHER_PEERS)
    return (any(all(name in row for row in rows) for name in BENDER_MODES)
            and any(all(name in row for row in rows) for name in peers))


def render(result):
    arms = result["arms"]
    if not arms:
        return ""
    names = list(arms)
    rows = verified_samples(result)
    lines = ["## Startup, primes and Fibonacci", "",
             "Whole-process median milliseconds, including launch and any runtime JIT. "
             "Offline builds and preflight launches are excluded.", ""]
    if result["smoke"]:
        lines.extend(["**Smoke run: output checks only; no timings for publication.**", ""])
    lines.extend(["| Workload | " + " | ".join(names) + " |", "|---|" + "---:|" * len(names)])
    for row, samples in rows.items():
        cells = [("pass" if result["smoke"] else f"{median(samples[name]):.3f}")
                 if name in samples else "—" for name in names]
        lines.append(f"| {row} | " + " | ".join(cells) + " |")
    for name, arm in arms.items():
        version = arm.get("version")
        lines.append(f"\n- **{name}**: {arm['status']}" + (f" ({version})" if version else ""))
        for row, failure in arm["failures"].items():
            lines.append(f"  - {row}: {failure}")
        if builds := [f"{program}: {build['ms']:.3f} ms" for program, build in arm["builds"].items()
                      if build["rc"] == 0]:
            lines.append("  - Offline builds: " + "; ".join(builds))
    return "\n".join(lines) + "\n"


def run(ctx):
    sources = Path(ctx.repo) / "bench/micro/ruby-native"
    wanted = [name for name in ctx.langs if name in (*BENDER_MODES, *PEERS, *OTHER_PEERS)]
    result = {"blocks": ctx.blocks, "smoke": ctx.smoke, "arms": {}}
    if not wanted:
        return result, ""
    build = Path(ctx.build) / SUITE
    build.mkdir(parents=True, exist_ok=True)
    cwd = Path(tempfile.mkdtemp(prefix="run-", dir=build))
    arms = result["arms"]
    make_error = None
    if any(name in BENDER_MODES for name in wanted) and ctx.build_bender:
        try:
            ctx.sh(["make", "-C", ctx.repo, "-j2"], what="make bender")
        except langs.BuildError as exc:
            make_error = str(exc)
    for name in wanted:
        ctx.log(f"[{SUITE}] preparing {name}")
        directory = cwd / name
        directory.mkdir()
        arm = arms[name] = {"status": "ready", "commands": {}, "builds": {},
                            "warmups": {}, "samples": {}, "failures": {}}
        try:
            if make_error and name in BENDER_MODES:
                raise langs.BuildError(make_error)
            setup(ctx, name, sources, directory, arm)
        except langs.Skip as exc:
            arm["status"] = f"skipped: {exc}"
        except langs.BuildError as exc:
            arm["status"] = f"failed: {exc}"

    cases = [(name, row) for row in CASES for name in wanted if arms[name]["status"] == "ready"]
    if not ctx.smoke:
        for name, row in cases:
            arm = arms[name]
            sample = capture(arm["commands"][row], arm["env"], cwd / name, 120)
            arm["warmups"][row] = sample
            if not accepted(sample, CASES[row][1]):
                arm["failures"][row] = f"preflight rejected (rc={sample['rc']}); see results.json"
        cases = [(name, row) for name, row in cases if row not in arms[name]["failures"]]
    for block in range(ctx.blocks):
        cut = (block // 2) % len(cases) if cases else 0
        order = cases[cut:] + cases[:cut]
        if block % 2:
            order.reverse()
        for name, row in order:
            ctx.log(f"[{SUITE}] block {block} {row}/{name}")
            arm = arms[name]
            sample = capture(arm["commands"][row], arm["env"], cwd / name, 120)
            arm["samples"].setdefault(row, []).append(dict(sample, block=block))
            if not accepted(sample, CASES[row][1]):
                arm["failures"][row] = f"timed output rejected (block {block}, rc={sample['rc']}); see results.json"
    for arm in arms.values():
        if arm["status"] == "ready":
            arm["status"] = "partial: one or more cases failed" if arm["failures"] else "verified"
    return result, render(result)
