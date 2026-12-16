"""AI-authored supplemental measurements for the 4863bde4a comparison."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

BENCH = Path(__file__).resolve().parents[2]
ROOT = BENCH.parent
VM = ROOT / "build/bender"
EXT = BENCH / "micro/extended"
GAME = BENCH / "benchmarksgame"
CROSS = BENCH / "cross-runtime"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1", BENDER_TOOLS=str(ROOT / "tools"))
sys.path.insert(0, str(BENCH / "micro/panel"))
import measure


def module(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def run(cmd, cwd=ROOT, env=ENV, limit=600):
    p = subprocess.run(cmd, stdin=subprocess.DEVNULL, capture_output=True,
                       cwd=cwd, env=env, timeout=limit)
    if p.returncode:
        raise RuntimeError(f"{cmd}: {p.returncode}: {p.stderr[-1200:]!r}")
    return p


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def extended(out, tmp, repairs):
    idiom = module(EXT / "idiomatic-compare.py")
    data = {}
    if repairs:
        names = ["lru", "spectral-norm", "fannkuch-redux"]
    else:
        names = []
    for name, entry, args, _, expected, cmp, tol, sources in idiom.manifest_rows(EXT, "bench", names):
        jobs = {}
        env = {**ENV, **entry["env"], **idiom.BENCH_ENV, "BENDER_ROOT_TURN_REUSE": "1"}
        cwd = entry["cwd"].format(ext=EXT, out=tmp, src=sources[0].parent)
        if repairs:
            cwd = tmp
            exe = tmp / name
            if name == "lru":
                shutil.copy2(EXT / "lru/go/1.go", tmp)
                shutil.copy2(EXT / "lru/go/go.sum", tmp)
                (tmp / "go.mod").write_text("module lru\n\ngo 1.22\n\nrequire github.com/elliotchance/orderedmap v1.8.0\n")
                run(["go", "build", "-mod=readonly", "-o", exe, "1.go"], tmp)
                jobs["go"] = [exe]
            else:
                # Same load-time reader feature choice as p9-check-comparators.py.
                man = json.loads((EXT / "manifest.json").read_text())
                e = next(e for e in man["entries"] if e["id"] == name + "/sbcl")
                cmd = [s.format(srcs=EXT / e["src_dir"] / "1.cl", bin=exe)
                       for s in shlex.split(e["build"][0])]
                cmd[2:2] = ["--no-sysinit", "--no-userinit"]
                i = cmd.index("--load")
                source = json.dumps(cmd[i + 1])
                cmd[i:i+2] = ["--eval", f'(let ((*features* (remove :sb-thread *features*))) (load {source}))']
                run(cmd, tmp)
                jobs["sbcl-serial"] = [exe]
        else:
            records = sources[0].with_name(name + "-records.ben")
            for src in [*sources, *([records] if records.exists() else [])]:
                exe = tmp / src.stem
                run([VM, "--aot", src, "--native", "--no-auto-pgo", "--no-jit", "-o", exe], env=env)
                kind = src.stem.removeprefix(name).lstrip("-") or "stock"
                jobs[kind + "-native"] = [exe]
                jobs[kind + "-vm"] = [VM, "--no-jit", src]
        small = next(idiom.manifest_rows(EXT, "check", [name]))
        for block in range(-1, 5):
            for arm in (list(jobs) if block % 2 == 0 else reversed(jobs)):
                key = name + "/" + arm
                argv, oracle = (small[2], small[4]) if block < 0 else (args, expected)
                sample = measure.run_once([str(x) for x in jobs[arm] + argv], env,
                                          str(out / "extended/build/spin") if block >= 0 else None,
                                          cwd=cwd, timeout=600)
                if sample["rc"] or not idiom.verify(sample["stdout"].encode(), oracle, cmp, tol):
                    raise ValueError((key, sample["rc"], sample["stderr_tail"]))
                if block >= 0:
                    data.setdefault(key, []).append(sample["wall_s"] * 1000)
        print(name, "OK", flush=True)
        write(out / ("repairs.json" if repairs else "variants.json"), data)


def game(out, tmp):
    g = module(GAME / "compare-languages.py")
    data = {}
    for name, (small, perf, _) in g.t.CASES.items():
        jobs = {"vm": [VM, "--no-jit", GAME / (name + ".ben")]}
        alt = GAME / (name + "-tvec.ben")
        if alt.exists():
            exe = tmp / (name + "-tvec")
            run([VM, "--aot", alt, "--native", "--no-auto-pgo", "--no-jit", "-o", exe])
            jobs.update({"tvec-native": [exe], "tvec-vm": [VM, "--no-jit", alt]})
        for arm, cmd in jobs.items():
            key = name + "/" + arm
            for i in range(-2, 5):
                size, n = ("small", small) if i == -2 else ("perf", perf)
                _, digest = g.ref(name, size)
                row = g.t.run(tmp / "runs" / key / str(i), cmd + ([] if n is None else [str(n)]),
                              ENV, g.input_path(name, size), timed=True)
                if row["status"] or row["stdout_sha256"] != digest:
                    raise ValueError((key, row))
                if i >= 0:
                    data.setdefault(key, []).append(row["elapsed_ns"] / 1e6)
            print(key, "OK", flush=True)
            write(out / "game-extra.json", data)


def wave(out, tmp):
    run(["go", "build", "-o", tmp / "wave-go", "wave.go"], CROSS)
    run(["erlc", "-o", tmp, "wave.erl"], CROSS)
    run(["cargo", "build", "--locked", "--release", "--target-dir", tmp], CROSS / "wave-rust")
    scale = module(CROSS / "run-wave-scale.py")
    arms = scale.arms(VM)
    arms[2]["argv"][-2] = str(tmp)
    arms[3]["argv"] = [str(tmp / "wave-go")]
    arms += [{"tag": "local", "unit": "proc", "argv": [str(VM), str(CROSS / "wave.ben")],
              "env": {"BENDER_LANES": "0", "BENDER_NO_PROFILE": "1"}},
             {"tag": "tokio", "unit": "task", "argv": [str(tmp / "release/wave-rust")]},
             {"tag": "asyncio", "unit": "task", "argv": [sys.executable, str(CROSS / "wave.py")]},
             {"tag": "ruby-lazy", "unit": "fiber", "argv": ["/opt/homebrew/opt/ruby/bin/ruby", str(CROSS / "wave.rb")]}]
    data = {}
    for n in scale.DEFAULT_SIZES:
        for i in range(5 if n == 1000000 else 1):
            for arm in arms.copy()[::(-1 if i % 2 else 1)]:
                row = scale.run_one(arm, n, 180)
                data.setdefault(str(n) + "/" + arm["tag"], []).append(row)
                print(n, arm["tag"], row, flush=True)
                if not row["ok"] or row["total_ms"] is None:
                    arms.remove(arm)
                write(out / "wave.json", data)


def startup(out, tmp):
    cases = {}
    for mode in ("bender-source", "bender-aot", "bender-native", "sbcl"):
        cmd = [sys.executable, "-B", BENCH / "ttfx-kernels/run_p1.py", "--mode", mode, "--samples", "5"]
        if mode in ("bender-aot", "bender-native"):
            flags = ["--native", "--no-auto-pgo"] if mode == "bender-native" else []
            start = time.monotonic()
            run([VM, "--aot", BENCH / "ttfx-kernels/p1.ben", *flags, "-o", tmp / mode])
            cases[mode + "-build-ms"] = (time.monotonic() - start) * 1000
            cmd += ["--binary", tmp / mode]
        cases[mode] = run(cmd).stdout.decode().splitlines()
    write(out / "startup.json", cases)
    data = {}
    exe = tmp / "local"
    run([VM, "--aot", BENCH / "run.ben", "--native", "--no-auto-pgo", "--no-jit", "-o", exe])
    for mode, cmd in [("native", [exe]), ("vm", [VM, "--no-jit", BENCH / "run.ben"])]:
        data[mode] = [run(cmd).stdout.decode().splitlines() for _ in range(5)]
    write(out / "local.json", data)


def runtime(out, tmp):
    data = {}
    jobs = {}
    for name in ("pipe-rt", "thread-handoff"):
        run(["cc", "-O2", BENCH / (name + ".c"), "-o", tmp / name])
        jobs[name] = ([tmp / name], {})
    run(["erlc", "-o", tmp, BENCH / "agents_erl.erl", BENCH / "wave.erl"])
    run(["go", "build", "-o", tmp / "wave-go", BENCH / "wave-go.go"])
    jobs["agents-erl"] = (["erl", "-noshell", "-pa", tmp, "-run", "agents_erl",
                           "main", "100000", "8", "-s", "init", "stop"], {})
    jobs["old-wave-erl"] = (["erl", "-noshell", "-pa", tmp, "-run", "wave", "main", "100000"], {})
    jobs["old-wave-go"] = ([tmp / "wave-go", "100000"], {})
    for name in ("thread", "ractor"):
        jobs["ruby-" + name] = (["/opt/homebrew/opt/ruby/bin/ruby", CROSS / f"wave-{name}.rb", "500"], {})
    jobs["ruby-eager"] = (["/opt/homebrew/opt/ruby/bin/ruby", CROSS / "wave.rb", "500"], {"WAVE_RB_EAGER": "1"})
    for spec in ("concurrency", "agents 100000 8", "agents-lanes 100000 8 4",
                 "agents-multithread 5000 8 20", "gc-barrier", "lane-rt 2000", "lanes-comms",
                 "lanes-hop", "spawn-exit-scaling 40000 5000", "hops 100000 0",
                 "hops 100000 100000", "spawn-only-chain 100000", "wave 100000",
                 "cross-runtime/closure-load 100000 100", "cross-runtime/num-kernel 400",
                 *("proc-footprint 100000 " + s for s in ("inert", "captured", "parked")),
                 *(f"cross-runtime/wave-{s} 100000" for s in ("phased", "warm", "defproc", "fenced")),
                 *(f"cross-runtime/proc-map-api {s} 4 4096 10000" for s in ("seq", "actors", "api16", "api64"))):
        name, *args = spec.split()
        routed = "wave" in name or name in ("spawn-only-chain", "hops")
        jobs[spec] = ([VM, "--no-jit", BENCH / (name + ".ben"), *args], {"BENDER_LANES": "11" if routed else "0"})
    for mode in ("small", "large", "array"):
        jobs["gc-cost-" + mode] = ([VM, "--no-jit", BENCH / "tvec/gc-cost.ben"], {"TVEC_BENCH_MODE": mode})
    for name, (cmd, env) in jobs.items():
        rows = []
        for i in range(5):
            start = time.monotonic()
            try:
                p = run(cmd, env={**ENV, **env}, limit=120)
            except (RuntimeError, subprocess.TimeoutExpired) as exc:
                rows.append({"error": str(exc)})
                break
            rows.append({"ms": (time.monotonic() - start) * 1000, "stdout": p.stdout.decode(),
                         "stderr": p.stderr.decode()})
        data[name] = rows
        print(name, rows[-1].get("error", "ok"), flush=True)
        write(out / "runtime.json", data)


def numba(out, tmp):
    rows = []
    for i in range(5):
        p = run([out / "numba39/bin/python", BENCH / "micro/upstream/numba/perf.py"],
                env={**ENV, **measure.SINGLE_THREAD_ENV, "NUMBA_CACHE_DIR": str(tmp)})
        row = measure.parse_rows(p.stdout.decode())
        if len(row) != 8:
            raise ValueError(p.stdout)
        rows.append(row)
    write(out / "numba.json", rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    actions = {"game": game, "wave": wave, "startup": startup, "runtime": runtime, "numba": numba}
    parser.add_argument("action", choices=["variants", "repairs", *actions])
    opts = parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        args = (opts.directory.resolve(), Path(scratch))
        if opts.action in ("variants", "repairs"):
            extended(*args, opts.action == "repairs")
        else:
            actions[opts.action](*args)
