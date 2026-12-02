#!/usr/bin/env python3
"""Run a closed numeric Bender function; BENDER_JIT=clang enables desktop tiering."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


PACKAGE = Path(__file__).resolve().parent / "desktop-jit"
sys.path.insert(0, str(PACKAGE))
from child import CompileError, compile_unit


# Appended to the shared Tier-B emitter's complete TU, no changes to its
# guards/arithmetic. Only the versioned getter is exported from the library.
EXPORT = b"""
typedef struct {
    uint32_t version, bytes, descriptor_bytes, word_bytes;
    const BenderNativeCode *code;
    uint64_t (*entries)(void);
    uint64_t (*ops)(void);
} DesktopUnit;
static uint64_t desktop_entries(void) { return nx_1_entries; }
static uint64_t desktop_ops(void) { return nx_1_ops; }
__attribute__((visibility("default"))) const DesktopUnit *desktop_jit_unit(void) {
    static const DesktopUnit u={1,sizeof(DesktopUnit),sizeof(BenderNativeCode),sizeof(Bender),
                                &nx_1_code,desktop_entries,desktop_ops};
    return bender_jit_executor_unit_v1()==u.code ? &u : 0;
}
"""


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
    env = {"PATH": "/usr/bin:/bin", "LANG": "C", "LC_ALL": "C", "BENDER_JIT": mode,
           "BENDER_LANES": "0", "BENDER_TIMESLICE": "1", "BENDER_NO_PROFILE": "1",
           "BENDER_NATIVE_EXECUTORS": "1"}
    with tempfile.TemporaryDirectory(prefix="bender-desktop-jit-") as scratch:
        root = Path(scratch)
        env.update(HOME=scratch,TMPDIR=scratch)
        artifact = root/"selected.dylib"
        cmd = [str(PACKAGE/"host"), str(source), str(args.threshold), str(args.calls),
               str(artifact), *args.numbers]
        start=time.monotonic()
        proc=subprocess.Popen(cmd, cwd=PACKAGE,env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE)
        result={}
        try:
            compile_ms=None
            # Exactly one owner, one request on private anonymous pipes, no
            # reusable job IDs, queues or unsolicited completions. A fresh
            # process and private artifact directory per invocation.
            for line in proc.stdout:
                key, _, value=line.decode().strip().partition(" ")
                if key=="compile":
                    if compile_ms is not None or mode!="clang" or not 0<int(value)<=256*1024:
                        raise RuntimeError("invalid compiler rendezvous")
                    unit=proc.stdout.read(int(value))
                    if len(unit)!=int(value):
                        raise RuntimeError("truncated executor unit")
                    t=time.monotonic()
                    try:
                        built=compiler(unit+EXPORT,root,PACKAGE/"include")
                        # Atomic fresh path; no library path comes from guest input.
                        os.link(built,artifact)
                        response=b"ready\n"
                    except (CompileError,OSError) as exc:
                        print(f"bender-jit: {exc}; interpreting",file=sys.stderr)
                        response=b"failed\n"
                    compile_ms=1000*(time.monotonic()-t)
                    proc.stdin.write(response)
                    proc.stdin.flush()
                else:
                    if key in result:
                        raise RuntimeError("duplicate host response")
                    result[key]=value
            if proc.wait()!=0:
                raise RuntimeError("host rejected input or could not complete")
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
            proc.stdin.close()
            proc.stdout.close()
        for key in ("calls","entries","ops","first_native_call"):
            result[key]=int(result[key])
        for key in ("jit_ms","cold_calls_ms","after_threshold_calls_ms"):
            result[key]=float(result[key])
        result.update(compile_link_ms=compile_ms,process_ms=1000*(time.monotonic()-start))
        return result


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--threshold",type=bounded_count,default=8,help="completed interpreted calls before compilation")
    parser.add_argument("--calls",type=bounded_count,default=32,help="total calls in one VM")
    parser.add_argument("file",help="one (fn [args] expression)")
    parser.add_argument("numbers",nargs="*",help="one finite number per parameter")
    args=parser.parse_args()
    try:
        print(json.dumps(launch(args),sort_keys=True))
    except (OSError,RuntimeError,ValueError) as exc:
        parser.exit(1,f"bender-jit: {exc}\n")
