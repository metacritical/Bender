#!/usr/bin/env python3
"""Run a closed numeric Bender function; BENDER_JIT=clang enables desktop tiering."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time


PACKAGE = Path(__file__).resolve().parent / "desktop-jit"
sys.path.insert(0, str(PACKAGE))
from child import CompileError, compile_unit, _MAX_SOURCE
from cache import ArtifactCache, UnsafeJob


# Appended to the shared Tier-B emitter's complete TU, no changes to its
# guards/arithmetic. Only the versioned getter is exported from the library.
EXPORT = b'\n#include "desktop-unit.h"\nDESKTOP_EXPORT_LEAF(1)\n'


def bounded_count(s):
    n = int(s)
    if not 1 <= n <= 1_000_000:
        raise argparse.ArgumentTypeError("expected a count in 1..1000000")
    return n


def launch(args, compiler=compile_unit):
    source = Path(args.file).resolve()
    if not source.is_file():
        raise ValueError("expected a regular source file")
    mode = os.environ.get("BENDER_JIT", "")
    if mode not in ("", "clang"):
        print(f"bender-jit: unsupported backend {mode!r}; interpreting", file=sys.stderr)
    cache_dir = getattr(args, "cache_dir", None) if mode == "clang" else None
    with ArtifactCache(cache_dir, PACKAGE) as cache, cache.scratch_directory() as scratch:
        if scratch is None:
            mode = ""
        # The interpreter-only host never consults the placeholder path.
        artifact = (scratch or Path("/nonexistent")) / "selected.dylib"
        start = time.monotonic()
        result = _run_host(args, source, mode, artifact, cache, compiler)
        result["process_ms"] = 1000 * (time.monotonic() - start)
        cache.finish(result, artifact)
        result.update(cache.fields())
        return result


def _run_host(args, source, mode, artifact, cache, compiler):
    root = artifact.parent
    env = {"PATH": "/usr/bin:/bin", "LANG": "C", "LC_ALL": "C", "BENDER_JIT": mode,
           "BENDER_LANES": "0", "BENDER_TIMESLICE": "1", "BENDER_NO_PROFILE": "1",
           "BENDER_NATIVE_EXECUTORS": "1", "BENDER_NATIVE_SCALAR_STRIPS": "1",
           "HOME": str(root), "TMPDIR": str(root)}
    cmd = [str(PACKAGE/"host"), str(source), str(args.threshold), str(args.calls),
           str(artifact), *args.numbers]
    proc = subprocess.Popen(cmd, cwd=PACKAGE, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    metrics = dict(compile_link_ms=None, compiler_invocations=0)
    result = {}
    requested = ready = False
    try:
        for line in proc.stdout:
            key, _, value = line.decode().strip().partition(" ")
            if key == "compile":
                if requested or mode != "clang" or not 0 < int(value) <= _MAX_SOURCE:
                    raise RuntimeError("invalid compiler rendezvous")
                requested = True
                unit = proc.stdout.read(int(value))
                if len(unit) != int(value):
                    raise RuntimeError("truncated executor unit")
                unit += EXPORT
                if len(unit) <= _MAX_SOURCE:
                    try:
                        ready = cache.restore(unit, artifact)
                    except UnsafeJob as exc:
                        print(f"bender-jit: {exc}; interpreting in current VM", file=sys.stderr)
                    else:
                        if not ready:
                            t = time.monotonic()
                            try:
                                include = cache.compiler_input(PACKAGE / "include")
                                metrics["compiler_invocations"] += 1
                                built = compiler(unit, root, include)
                                os.link(built, artifact)
                                cache.built = built
                                ready = True
                            except (CompileError, OSError) as exc:
                                print(f"bender-jit: {exc}; interpreting", file=sys.stderr)
                            metrics["compile_link_ms"] = 1000 * (time.monotonic() - t)
                proc.stdin.write(b"ready\n" if ready else b"failed\n")
                proc.stdin.flush()
            else:
                if key in result:
                    raise RuntimeError("duplicate host response")
                result[key] = value
        rc = proc.wait()
        if rc:
            if ready:
                reason = f"signal {-rc}" if rc < 0 else f"exit {rc}"
                raise RuntimeError(f"host failed after receiving a JIT artifact ({reason}); not replayed")
            raise RuntimeError("host rejected input or could not complete")
        for key in ("calls", "entries", "ops", "first_native_call", "native_return_exits"):
            result[key] = int(result[key])
        for key in ("jit_ms", "cold_calls_ms", "after_threshold_calls_ms", "first_result_ms",
                    "first_native_ms", "emit_ms", "load_lookup_ms", "verify_install_ms"):
            result[key] = float(result[key])
    except (OSError, RuntimeError, ValueError, KeyError) as exc:
        if ready:
            # Never rerun a failed artifact run; that would hide native bugs
            # or interpret different source. Only the matching cache token
            # (if any) is eligible for eviction.
            cache.reject()
        if isinstance(exc, KeyError):
            raise RuntimeError("incomplete host response") from exc
        raise
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        proc.stdin.close()
        proc.stdout.close()
    result.update(metrics)
    return result


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--threshold",type=bounded_count,default=8,help="completed interpreted calls before compilation")
    parser.add_argument("--calls",type=bounded_count,default=32,help="total calls in one VM")
    parser.add_argument("--cache-dir", help="store the cache in a versioned child of this private local directory")
    parser.add_argument("file",help="one (fn [args] expression)")
    parser.add_argument("numbers",nargs="*",help="one finite number per parameter")
    args=parser.parse_args()
    try:
        print(json.dumps(launch(args),sort_keys=True))
    except (OSError,RuntimeError,ValueError) as exc:
        parser.exit(1,f"bender-jit: {exc}\n")
