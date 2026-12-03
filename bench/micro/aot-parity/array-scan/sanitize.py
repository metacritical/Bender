"""AI-authored sanitizer and actual-entry gate for ordinary AOT array regions.

Run integrated.py and ../array-clip/run.py first. Only the proof links (not
timed applications) use a separately instrumented build of the same runtime.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]


def run(scan, clip, out):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "SCAN_", "CLIP_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_SCHED_RUNNEXT="0", BENDER_NATIVE_EXECUTORS="1")
    flags = ["cc", "-g", "-O1", "-fPIC", "-fvisibility=hidden", "-std=c99", "-ffp-contract=off",
             "-fwrapv", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core", "-DBENDER_NATIVE_EXECUTORS"]
    obj = out / "runtime.o"
    subprocess.run([*flags, "-c", "build/c/bender.c", "-o", obj], cwd=ROOT, check=True)
    src = (scan / "on-native/native.c").read_text()
    anchor = "double limit=bender_unwrap_number("
    assert src.count(anchor) == 3
    for k in range(3):
        src = src.replace(anchor, f"scan_hits[{k}]++; double limit = bender_unwrap_number(", 1)
    audit = out / "scans.c"
    audit.write_text("#include <stdio.h>\nstatic unsigned scan_hits[3];\n" + src + """
__attribute__((destructor)) static void report_hits(void) {
    fprintf(stderr, "scan entries %u %u %u\\n", scan_hits[0], scan_hits[1], scan_hits[2]);
}
""")
    proof = json.loads((scan / "receipt.json").read_text())
    receipts = {}
    for name, files, expected, extra in [
        ("scan", [scan / "host.c", audit, HERE / "proof.c", HERE / "registry-proof.c"],
         proof["vm_trace_sha256"], {"SCAN_VERIFY_REGISTRY": "1"}),
        ("clip", [clip / "proof-host.c", clip / "observed-native.c", HERE.parent / "array-clip/proof.c"],
         json.loads((clip / "report.json").read_text())["trace_sha256"], {"CLIP_OBSERVE": "1"}),
    ]:
        exe = out / name
        subprocess.run([*flags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NO_PGO", "-rdynamic",
                        *files, obj, "-lm", "-lpthread", "-o", exe], cwd=ROOT, check=True)
        p = subprocess.run([exe], env={**env, **extra}, capture_output=True)
        (out / (name + ".err")).write_bytes(p.stderr)
        p.check_returncode()
        digest = hashlib.sha256(p.stdout).hexdigest()
        if name == "clip":
            # ASan uses a different heap address range. Only the tuple address
            # in this one VM type-error message is process-specific.
            oracle = (clip / "oracle.trace").read_bytes()
            assert hashlib.sha256(oracle).hexdigest() == expected
            ptr = rb"(expected array, table or buffer, got <tuple )0x[0-9A-Fa-f]+(>)"
            assert re.sub(ptr, rb"\1ADDR\2", p.stdout) == re.sub(ptr, rb"\1ADDR\2", oracle)
        else:
            assert digest == expected
        last = p.stderr.decode().strip().splitlines()[-1]
        if name == "scan":
            assert last.startswith("scan entries ") and all(int(v) > 0 for v in last.split()[2:])
        receipts[name] = {"vm_trace_sha256": expected, "sanitized_trace_sha256": digest, "observations": last}
    (out / "receipt.json").write_text(json.dumps(receipts, indent=2) + "\n")
    print(receipts)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ("scan", "clip", "out"):
        p.add_argument(arg, type=Path)
    a = p.parse_args()
    run(a.scan.resolve(), a.clip.resolve(), a.out.resolve())
