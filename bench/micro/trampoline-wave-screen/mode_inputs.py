"""AI-authored fresh build and cross-runtime inputs for the wave matrix."""
import hashlib
import os
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parents[3]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fresh_runtime(out, jobs):
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    runtime = out / "runtime"
    subprocess.run(["git", "worktree", "add", "--quiet", "--detach", runtime, revision], cwd=ROOT,
                   check=True, stdout=subprocess.DEVNULL)
    env = {k: v for k, v in os.environ.items() if k not in ("MAKEFLAGS", "MFLAGS", "CFLAGS", "LDFLAGS", "CC", "HOSTCC")
           and not k.startswith(("BENDER_", "JANET_"))}
    logpath = out / "fresh-runtime.log"
    start = time.perf_counter()
    with logpath.open("wb") as log:
        subprocess.run(["make", f"-j{jobs}", "NATIVE_EXECUTORS=1"], cwd=runtime, env=env, check=True,
                       stdout=log, stderr=subprocess.STDOUT, timeout=600)
    return runtime, {"offline_build_ms": (time.perf_counter() - start) * 1000,
                     "log_sha256": sha(logpath)}


def build_references(out, env):
    src = ROOT / "bench/cross-runtime"
    programs, builds = {}, {}

    def build(name, cmd, artifact, version, sources, settings=env):
        start = time.perf_counter()
        with (out / f"{name}.build.log").open("wb") as log:
            subprocess.run(cmd, env=settings, check=True, stdout=log, stderr=subprocess.STDOUT, timeout=180)
        builds[name] = {"command": list(map(str, cmd)), "version": version,
                        "offline_build_ms": (time.perf_counter() - start) * 1000, "artifact_sha256": sha(artifact),
                        "source_sha256": {p.name: sha(p) for p in sources}}

    go = out / "wave-go"
    goenv = {**env, "GOTOOLCHAIN": "local", "GOFLAGS": "", "GOENV": "off"}
    version = subprocess.check_output(["go", "version"], env=goenv, text=True).strip()
    build("go", ["go", "build", "-trimpath", "-o", go, src / "wave.go"],
          go, version, (src / "wave.go",), goenv)
    programs["go"] = ([go], {"GOMAXPROCS": "1"})

    erlopts = ["+S", "1:1", "+P", "8000000", "-noshell"]
    version = subprocess.check_output(
        ["erl", *erlopts, "-eval", "io:format(\"~s\",[erlang:system_info(otp_release)]),halt()."],
        text=True, env=env).strip()
    build("erlang", ["erlc", "-o", out, src / "wave.erl"], out / "wave.beam", version, (src / "wave.erl",))
    programs["erlang"] = (["erl", *erlopts, "-pa", out, "-run", "wave", "main"], {})

    rust_src = src / "wave-rust"
    target = out / "rust-target"
    rust = target / "release/wave-rust"
    version = subprocess.check_output(["rustc", "--version"], env=env, text=True).strip()
    build("rust-tokio", ["cargo", "build", "--release", "--locked", "--target-dir", target,
                        "--manifest-path", rust_src / "Cargo.toml"], rust, version,
          (rust_src / "Cargo.toml", rust_src / "Cargo.lock", rust_src / "src/main.rs"))
    programs["rust-tokio"] = ([rust], {})
    return programs, builds
