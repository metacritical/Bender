"""AI-authored matched iteration_pi_sum experiment. Run from any directory."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import time

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
UPSTREAM = HERE.parent / "upstream"
VM = REPO / "build/bender"
EXPECTED = "1.6448340718480652"  # rounded binary64, left-to-right addition
SAMPLES = 7


def extract(file, start, end):
    text = (UPSTREAM / file).read_text()
    return text[text.index(start):text.index(end, text.index(start))]


def prepare(root):
    # Use the vendored function definitions. JS needs the same outer store as
    # the other ports, so a JIT cannot simply discard 499 independent sums.
    js = extract("javascript/perf.js", "    function pisum()", "    tmin =")
    js = js.replace("        }\n        return sum;", "            sink[0] = sum;\n        }\n        return sink[0];")
    assert "sink[0] = sum" in js
    kernels = {
        "jl": extract("julia/perf.jl", "const _pisum_vol", "@test abs(pisum()"),
        "lisp": extract("sbcl/perf.lisp", "(defvar *pisum-vol*", ";;; -----"),
        "js": "const sink = new Float64Array(1);\n" + js,
        "ben": extract("bender/perf.ben", "(def pisum-vol", "# -----"),
    }
    headers = {"jl": "using Printf\n",
               "lisp": "(declaim (optimize (speed 3) (safety 0) (debug 0) (space 0)))\n"}
    for ext, kernel in kernels.items():
        (root / f"pi.{ext}").write_text(headers.get(ext, "") + kernel + (HERE / f"driver.{ext}").read_text())


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def commands(root):
    return {
        "julia": ["julia", "--startup-file=no", "-t1", root / "pi.jl"],
        "sbcl": ["sbcl", "--noinform", "--no-userinit", "--script", root / "pi.lisp"],
        "node": ["node", root / "pi.js"],
        "vm": [VM, root / "pi.ben"],
        "native-off": [root / "native-off"],
        "strips": [root / "strips"],
    }


def env():
    # Do not inherit an experimental compiler/profiler switch from the caller.
    clean = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    return dict(clean, BENDER_TOOLS=str(REPO / "tools"), BENDER_NATIVE_EXECUTORS="1",
                BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1", JULIA_NUM_THREADS="1",
                OPENBLAS_NUM_THREADS="1", VECLIB_MAXIMUM_THREADS="1")


def build(root, name, enable, tools=None):
    with (root / f"{name}.build.log").open("w") as log:
        subprocess.run([VM, "--aot", root / "pi.ben", "--native", "--no-auto-pgo",
                        "-o", root / name], cwd=REPO, check=True, stdout=log, stderr=subprocess.STDOUT,
                       env=dict(env(), BENDER_TOOLS=str(tools or REPO / "tools"),
                                BENDER_NATIVE_SCALAR_STRIPS=str(int(enable))))
    generated = (root / f"{name}-native/native.c").read_text()
    if ("Unboxed scalar strip" in generated) != enable:
        raise ValueError(f"unexpected lowering in {name}")


def panel(root, arms):
    if (root / "panel.json").exists() or (root / "partial.json").exists():
        raise ValueError("panel already exists; use a fresh directory")
    result = {"host": platform.platform(), "blocks": [], "hashes": {},
              "argv": {arm: list(map(str, cmd)) for arm, cmd in arms.items()}}
    for cmd in arms.values():
        for path in (shutil.which(str(cmd[0])), cmd[-1]):
            if path and Path(path).is_file():
                result["hashes"][str(path)] = digest(path)
    # Williams orders; reverse the square for odd counts to balance carryover.
    names = list(arms)
    n = len(names)
    offsets = [0] + [((k + 1) // 2 if k % 2 else n - k // 2) for k in range(1, n)]
    for b in range(n * (2 if n % 2 else 1)):
        block = {}
        order = [names[(b + offset) % n] for offset in offsets]
        for name in (order if b < n else reversed(order)):
            load = os.getloadavg()
            start = time.perf_counter()
            p = subprocess.run(arms[name], env=env(), capture_output=True, text=True, check=True)
            wall = time.perf_counter() - start
            rows = [s.split() for s in p.stdout.splitlines() if s.startswith("pi ")]
            if len(rows) != SAMPLES or any(v != EXPECTED for _, v, _ in rows):
                raise ValueError(f"{name}: bad results: {p.stdout} {p.stderr}")
            ms = [float(t) for _, _, t in rows]
            if not all(0 < t < 60000 for t in ms):
                raise ValueError(f"{name}: invalid clock values {ms}")
            block[name] = {"ms": ms, "wall_s": wall, "load_before": load, "load_after": os.getloadavg()}
        result["blocks"].append(block)
        (root / "partial.json").write_text(json.dumps(result, indent=2) + "\n")
    (root / "partial.json").rename(root / "panel.json")
    for name in arms:
        print(name, statistics.median(statistics.median(b[name]["ms"]) for b in result["blocks"]))


def profile(root, arms):
    # Separate, warmed processes; samples and profiler I/O never enter panel().
    for name, cmd in arms.items():
        e = dict(env(), PI_PROFILE="1", PI_OUTPUT=str(root / name))
        with (root / f"{name}.profile.log").open("w") as log:
            p = subprocess.Popen(cmd, env=e, stdout=subprocess.PIPE, stderr=log, text=True)
            try:
                for line in p.stdout:
                    log.write(line)
                    if line.strip() == "ready":
                        break
                else:
                    raise ValueError(f"{name} did not reach the warm kernel")
                if name not in ("sbcl", "node", "julia"):
                    subprocess.run(["sample", str(p.pid), "2", "1", "-file", root / f"{name}.sample"],
                                   stdout=log, stderr=log, check=True)
                rest, _ = p.communicate(timeout=90)
                log.write(rest)
                if p.returncode or "profile-ok" not in rest:
                    raise ValueError(f"{name} failed during profile")
            finally:
                if p.poll() is None:
                    p.kill()
                    p.wait()


def scheduler(root, binary):
    """Separate causal controls: identical image, changed scheduling or probing."""
    library = root / "kevent-profile.dylib"
    subprocess.run(["cc", "-O2", "-dynamiclib", HERE / "kevent-profile.c", "-o", library], check=True)
    modes = {"default": {}, "probe": {"DYLD_INSERT_LIBRARIES": str(library)},
             "cooperative": {"BENDER_TIMESLICE": "0"}}
    results = []
    for b in range(6):
        names = list(modes)
        order = names[b % 3:] + names[:b % 3]
        block = {}
        for name in (order if b < 3 else reversed(order)):
            p = subprocess.run([binary], env=dict(env(), **modes[name]), check=True,
                               text=True, capture_output=True)
            rows = [s.split() for s in p.stdout.splitlines() if s.startswith("pi ")]
            if len(rows) != SAMPLES or any(v != EXPECTED for _, v, _ in rows):
                raise ValueError(f"{name}: invalid output")
            data = {"ms": [float(t) for _, _, t in rows]}
            if name == "probe":
                line, = [s for s in p.stderr.splitlines() if s.startswith("kevent ")]
                _, calls, zero, elapsed = line.split()
                if not 0 < int(zero) <= int(calls):
                    raise ValueError("kevent probe inactive")
                data.update(calls=int(calls), zero_timeout=int(zero), total_kevent_ms=float(elapsed))
            block[name] = data
        results.append(block)
    (root / "scheduler.json").write_text(json.dumps(results, indent=2) + "\n")


def peer(root):
    root.mkdir(parents=True, exist_ok=False)
    source = root / "pi.ben"
    source.write_text(extract("bender/perf.ben", "(def pisum-vol", "# -----") + (HERE / "peer.ben").read_text())
    build(root, "peer", True)
    binary = root / "peer"
    text = subprocess.check_output([binary], env=env(), text=True, timeout=30)
    rows = [s.split() for s in text.splitlines()]
    if len(rows) != 8 or any(cols[:2] != ["peer", EXPECTED] for cols in rows):
        raise ValueError(f"invalid peer control output: {text}")
    receipt = {"authorship": "AI-authored same-lane service check", "source_sha256": digest(source),
               "binary_sha256": digest(binary), "runtime_sha256": digest(REPO / "build/libbender.a"),
               "rows": [dict(result=v, peer_ms=float(t), timer_elapsed_ms=float(dt), kernel_ms=float(total))
                        for _, v, t, dt, total in rows]}
    (root / "peer.json").write_text(json.dumps(receipt, indent=2) + "\n")


def native_pgo(root):
    root.mkdir(parents=True, exist_ok=False)
    prepare(root)
    source = root / "pi.ben"
    # The training oracle needs deterministic stdout. Both images still
    # execute the unchanged matched timing driver when launched without args.
    entry = "(main)\n(os/exit 0)"
    text = source.read_text()
    if text.count(entry) != 1:
        raise ValueError("pi driver entry changed")
    source.write_text(text.replace(entry, '(if (= "train" (get (dyn :args) 1))\n'
                                   '  (printf "train %.17g" (pisum))\n  (main))\n(os/exit 0)'))
    cache = root / "cache"
    cache.mkdir()
    build_env = dict(env(), XDG_CACHE_HOME=str(cache), BENDER_NATIVE_SCALAR_STRIPS="1")
    arms = {"julia": commands(root)["julia"]}
    receipt = {"authorship": "AI-authored matched native AOT PGO check", "training_argv": ["train"],
               "builds": {}, "checks": {}, "artifact_hashes": {}}
    files = [source, root / "pi.jl", REPO / "build/libbender.a"]
    for arm, opts in (("plain-strips", ["--no-auto-pgo"]), ("pgo-strips", ["--pgo", "train"])):
        binary = root / arm
        cmd = [VM, "--aot", source, "--native", *opts, "-o", binary]
        begin = time.perf_counter()
        proc = subprocess.run(cmd, cwd=REPO, env=build_env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        receipt["builds"][arm] = dict(command=list(map(str, cmd)), seconds=time.perf_counter() - begin,
                                      exit_status=proc.returncode)
        (root / f"{arm}.log").write_text(proc.stdout)
        proc.check_returncode()
        executor = root / f"{arm}-native/native.c"
        output = subprocess.check_output([binary, "train"], env=env(), text=True).strip()
        if output != "train " + EXPECTED or "Unboxed scalar strip" not in executor.read_text():
            raise ValueError(f"{arm}: incorrect training result or missing strip")
        if arm == "pgo-strips":
            if "pgo parity ok, installed" not in proc.stdout:
                raise ValueError("PGO image was not validated and installed")
            receipt["pgo_log"] = [line for line in proc.stdout.splitlines() if line.startswith(
                ("bender --aot:", "profile ", "native-executor ", "profile-merge:"))]
        arms[arm] = [binary]
        receipt["checks"][arm] = output
        files.extend([binary, root / f"{arm}.c", executor])
    receipt["artifact_hashes"] = {str(p): digest(p) for p in files}
    receipt["private_profile_hashes"] = {str(p.relative_to(cache)): digest(p) for p in cache.rglob("*.jdn")}
    panel(root, arms)
    receipt.update(json.loads((root / "panel.json").read_text()))
    (root / "pgo-panel.json").write_text(json.dumps(receipt, indent=2) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("action", choices=("prepare", "panel", "profile", "scheduler", "runtime-panel", "peer", "native-pgo"))
    ap.add_argument("directory", type=Path)
    ap.add_argument("--reference-tools", type=Path,
                    help="prepare: build the strips reference with the checkpoint tools directory")
    args = ap.parse_args()
    root = args.directory.resolve()
    if args.action == "native-pgo":
        native_pgo(root)
        return
    if args.action == "peer":
        peer(root)
        return
    if args.action == "prepare":
        root.mkdir(parents=True, exist_ok=False)
        prepare(root)
        build(root, "native-off", False)
        build(root, "strips", True, args.reference_tools)
        if args.reference_tools:
            build(root, "candidate", True)
        return
    if args.action == "runtime-panel":
        # Re-link exactly the same generated image and executor against the
        # rebuilt runtime. Keep the previous executable and its receipt intact.
        out = root / "runtime-followup"
        out.mkdir()
        binary = out / "candidate"
        subprocess.run(["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math",
                        "-ffp-contract=off", "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include",
                        root / "candidate.c", root / "candidate-native/native.c", REPO / "build/libbender.a",
                        "-lm", "-lpthread", "-o", binary], check=True, cwd=REPO)
        panel(out, {"julia": commands(root)["julia"], "previous": [root / "candidate"],
                    "candidate": [binary]})
        return
    arms = commands(root)
    if (root / "candidate").is_file():
        arms["candidate"] = [root / "candidate"]
    if args.action == "panel":
        panel(root, arms)
    elif args.action == "scheduler":
        scheduler(root, arms.get("candidate", arms["strips"])[0])
    else:
        profile(root, arms)


if __name__ == "__main__":
    main()
