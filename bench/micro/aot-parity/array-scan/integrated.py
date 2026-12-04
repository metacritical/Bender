"""AI-authored ordinary native AOT scan gate. Links each arm to one installed archive."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "quicksort")]
from compile import once
from measure import LINK_FLAGS, SETTINGS, sha, sources


def startup(out, env):
    samples = {"off": [], "on": []}
    for i in range(12):
        for a in (("off", "on") if i % 2 == 0 else ("on", "off")):
            start = time.perf_counter_ns()
            p = subprocess.run([out / a], env={**env, "SCAN_PHASE": "startup"}, capture_output=True, check=True)
            samples[a].append((time.perf_counter_ns() - start) / 1e6)
            assert not p.stdout
    return samples


def run(runtime, out, credit_window=False):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "SCAN_"))}
    env.update(SETTINGS, BENDER_TOOLS=str(runtime / "tools"), BENDER_SCHED_RUNNEXT="0")
    vm, archive = (runtime / "build" / f for f in ("bender", "libbender.a"))
    sealed = sha(archive)

    def cmd(args, label, **extra):
        start = time.perf_counter_ns()
        p = subprocess.run(args, cwd=runtime, env={**env, **extra}, capture_output=True, timeout=180)
        ms = (time.perf_counter_ns() - start) / 1e6
        (out / (label + ".log")).write_bytes(p.stderr + p.stdout)
        if p.returncode:
            raise RuntimeError(f"{label}: {p.returncode}: {p.stderr[-1200:]!r}")
        return p.stdout, ms

    src = out / "app.ben"
    src.write_text(sources() + (HERE / "fixture.ben").read_text())
    costs, native, manifests = {}, {}, {}
    for a in ("off", "on"):
        _, costs[a] = cmd([vm, "--aot", src, "--native", "--no-auto-pgo", "-o", out/a],
                          "build-"+a, BENDER_NATIVE_ARRAY_REGIONS=str(int(credit_window or a=="on")),
                          BENDER_NATIVE_ARRAY_SCAN_C_BATCH=str(int(credit_window and a=="on")))
        folder = out / (a+"-native")
        native[a] = folder/"native.c"
        manifests[a] = (folder/"native-executors.txt").read_text()
    plan = (out / "on-native/native-array-scans.jdn").read_text()
    assert '"qsort!" :partition @[12 17]' in plan and '"feature-prefix" :executor @[1]' in plan
    assert (" qsort!\n" in manifests["off"]) == credit_window and " qsort!\n" in manifests["on"]
    if credit_window:
        assert manifests["off"] == manifests["on"]
        marker = "for(int32_t j=0;j<cap;++j)"
        assert marker not in native["off"].read_text() and marker in native["on"].read_text()
    # The timing executables above are exactly what the ordinary CLI linked.
    # For the differential use the same sealed control image for each host.
    anchor = "      if (chunks_ok) {\n          /* mkimage appends"
    host = out / "host.c"
    host.write_text(once((out/"off.c").read_text(), anchor, """      if (chunks_ok) {
          extern void scan_partition_proof(BenderTable *);
          if (getenv("SCAN_VERIFY_REGISTRY")) scan_partition_proof(chunk_env);
          extern int scan_proof(BenderTable *); status = scan_proof(chunk_env); chunks_ok = 0;
      }
""" + anchor))
    oracle = out/"oracle-native.c"
    anchor = "static Bender cfun_executor_register(int32_t argc, Bender *argv)"
    oracle.write_text(once(native["off"].read_text(), anchor, "#define bender_native_registry_add(n) ((void)0)\n"
                           "#define bender_native_register(f,n) 0\n"+anchor))
    traces = {}
    for a,c in (("vm",oracle),*native.items()):
        exe=out/("proof-"+a)
        proof_flags = ("-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_ARRAY_SCAN_WINDOW_PROBE") if credit_window else ()
        cmd(["cc",*LINK_FLAGS,*proof_flags,"-std=c99","-Ibuild","-Isrc/include","-iquote","src/core","-Isrc/conf",
             "-DBENDER_NATIVE_EXECUTORS",host,c,HERE/"proof.c",HERE/"registry-proof.c",archive,
             "-lm","-lpthread","-o",exe],"link-"+a)
        proof_env = {"SCAN_VM_ORACLE": "1"} if a == "vm" else {"SCAN_VERIFY_REGISTRY": "1"} if a == "on" else {}
        if credit_window:
            proof_env["SCAN_CREDIT_PROOF"] = "1"
            if a == "on":
                proof_env["SCAN_EXPECT_WINDOW"] = "1"
        traces[a],_=cmd([exe], "trace-"+a, **proof_env)
    assert traces["vm"]==traces["off"]==traces["on"], "original-PC/frame/array differential failed"
    golden=json.loads((HERE.parent/"vector-check.json").read_text())["sha256"]
    for a in native:
        dest=out/(a+"-check")
        dest.mkdir()
        cmd([out/a],"vectors-"+a,SCAN_PHASE="check",SORT_CHECK=str(dest))
        assert {p.name:sha(p) for p in dest.iterdir()}=={k:v for k,v in golden.items() if "." in k}
    blocks=[]
    for i in range(12):
        row={}
        for phase in ("full-sort","threshold"):
            row[phase]={}
            for a in (("off","on") if i%2==0 else ("on","off")):
                text,ms=cmd([out/a],f"b{i}-{phase}-{a}",SCAN_PHASE=phase)
                vals=[l.split(",") for l in text.decode().splitlines()]
                assert len(vals)==12 and all(float(v)==(4999 if phase=="threshold" else 0.48583715455486565)
                                             for _,v in vals)
                row[phase][a]={"ms":median(int(t) for t,_ in vals[2:])/1e6,"process_ms":ms}
        blocks.append(row)
    summary={}
    for phase in blocks[0]:
        m={a:[b[phase][a]["ms"] for b in blocks] for a in native}
        ratios=[x/y for x,y in zip(m["on"],m["off"])]
        summary[phase]={"ms":{a:median(v) for a,v in m.items()},
                        "paired_ratio":median(ratios),"wins":sum(r<1 for r in ratios)}
    assert sealed == sha(archive)
    receipt={"authorship":"AI-authored matched ordinary AOT test and diagnostic", "archive_sha256":sealed,
             "comparison":"per-step C vs C credit window" if credit_window else "array regions off vs on",
             "binary_sha256":{a:sha(out/a) for a in native}, "build_ms":costs, "plan":plan,
             "vm_trace_sha256":hashlib.sha256(traces["vm"]).hexdigest(),
             "cases":traces["vm"].count(b"case "), "peer":traces["vm"].splitlines()[-1].decode(),
             "parks":sum(l.startswith(b"signal ") and b" frame " in l for l in traces["vm"].splitlines()),
             "blocks":blocks, "summary":summary, "startup_load_exit_ms":startup(out, env)}
    if credit_window:
        entries, = [line for line in (out/"trace-on.log").read_text().splitlines()
                    if line.startswith("scan credit windows: ")]
        receipt["window_entries"] = int(entries.removeprefix("scan credit windows: "))
        assert receipt["window_entries"] > 0
    (out/"receipt.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print(json.dumps(summary,indent=2))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("out",type=Path)
    p.add_argument("--runtime",type=Path,default=HERE.parents[3])
    p.add_argument("--credit-window",action="store_true",
                   help="compare existing C scans with the experimental C credit window")
    a=p.parse_args()
    run(a.runtime.resolve(),a.out.resolve(),a.credit_window)
