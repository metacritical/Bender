"""AI-authored warm-call comparison of a live unit and the same unit prelinked."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
from statistics import median
import struct
import subprocess
import time
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[3]


def run(out):
    out.mkdir(parents=True, exist_ok=False)
    launcher = ROOT / "build/bender-jit"
    package = launcher.parent / "desktop-jit"
    api = runpy.run_path(str(launcher))
    launch = api["launch"]
    source = ROOT / "examples/desktop-jit/reciprocal-squares.ben"
    args = SimpleNamespace(file=source, numbers=["1", "100001", "0"], calls=1024, threshold=1)
    bits = struct.pack(">d", sum_ordered(100000)).hex()
    unit = out / "unit.c"

    def compile_checked(data, directory, include):
        if unit.exists():
            assert unit.read_bytes() == data
        else:
            unit.write_bytes(data)
        return api["compile_unit"](data, directory, include)

    os.environ["BENDER_JIT"] = "clang"
    assert launch(args, compile_checked)["number_bits"] == bits
    pre = out / "prelinked"
    pre.mkdir()
    (pre / "tools").symlink_to(package / "tools")
    clang = "/usr/bin/clang"
    inc = str(package / "include")
    common = ["-std=c99", "-fPIC", "-fno-fast-math", "-ffp-contract=off", "-fwrapv",
              "-fno-math-errno", "-fno-trapping-math", "-fvisibility=hidden", "-I", inc]
    start = time.monotonic()
    subprocess.run([clang, "-O3", *common, "-c", unit, "-o", out / "unit.o"], check=True)
    subprocess.run([clang, "-O2", *common, "-DBENDER_NATIVE_EXECUTORS", "-DDESKTOP_JIT_TEST_AOT",
                    "-I", ROOT / "src/core", ROOT / "tools/desktop-jit/host.c", package / "runtime.o",
                    out / "unit.o", "-Wl,-export_dynamic", "-lm", "-lpthread", "-o", pre / "host"], check=True)
    offline_ms = (time.monotonic() - start) * 1000
    blocks = []
    for i in range(8):
        block = {}
        for arm in (("live", "linked") if i % 2 == 0 else ("linked", "live")):
            launch.__globals__["PACKAGE"] = package if arm == "live" else pre
            obs = launch(args, compile_checked)
            assert obs["number_bits"] == bits and obs["calls"] == args.calls
            if arm == "live":
                assert obs["status"] == "installed" and obs["compiler_invocations"] == 1
                assert obs["first_native_call"] == 2 and obs["native_return_exits"] == args.calls - 1
            else:
                assert obs["status"] == "aot-priority" and obs["compiler_invocations"] == 0
                assert int(obs["aot_entries"]) >= args.calls
            block[arm] = {k: obs[k] for k in ("first_result_ms", "compile_link_ms", "load_lookup_ms",
                                              "process_ms", "after_threshold_calls_ms", "compiler_invocations")}
            block[arm]["warm_ms"] = obs["after_threshold_calls_ms"] / (args.calls - 1)
        blocks.append(block)
    summary = {a: {k: median(b[a][k] for b in blocks) for k in ("first_result_ms", "process_ms", "warm_ms")}
               for a in blocks[0]}
    summary["paired_warm_ratio"] = median(b["live"]["warm_ms"] / b["linked"]["warm_ms"] for b in blocks)
    digest = lambda path: hashlib.sha256(path.read_bytes()).hexdigest()
    receipt = {"authorship": "AI-authored matched bounded reduction diagnostic", "calls": args.calls,
               "terms": 100000, "expected_bits": bits, "runtime_object_sha256": digest(package / "runtime.o"),
               "unit_sha256": digest(unit), "live_host_sha256": digest(package / "host"),
               "linked_host_sha256": digest(pre / "host"), "offline_unit_and_host_ms": offline_ms,
               "blocks": blocks, "summary": summary}
    (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(summary)


def sum_ordered(n):
    s = 0.0
    for i in range(1, n + 1):
        s += 1.0 / (i * i)
    return s


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    run(p.parse_args().out.resolve())
