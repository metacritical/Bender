"""AI-authored differential and paired AOT screen for short explicit hexadecimal integers."""
import argparse
import ctypes as C
import hashlib
import json
import os
from pathlib import Path
import random
from statistics import geometric_mean, median
import struct
import subprocess
import time


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def differential(paths):
    scans = []
    for path in paths:
        scan = C.CDLL(str(path)).bender_scan_number_base
        scan.argtypes = [C.c_char_p,C.c_int32,C.c_int32,C.POINTER(C.c_double)]
        scan.restype = C.c_int
        scans.append(scan)
    out = C.c_double()
    def result(scan, text, base):
        out.value = -1.375
        return scan(text,len(text),base,C.byref(out)), struct.pack("=d",out.value)
    rng = random.Random(1776)
    cases = [(b"fF" + bytes([c]) + b"02",16) for c in range(256)]
    for n in range(1,19):
        cases.extend((bytes(rng.choices(b"0123456789ABCDEFabcdef",k=n)),16) for _ in range(2048))
    for t in (b"",b"-0",b"0x99",b"12.3p-4",b"1&0a",b"9_8",b"f"*600,b"20000000000001",
              b"fffffffffffff",b"deadBEEF",b"1\0a",b"\xff"):
        cases.extend((t,b) for b in (0,2,8,10,16,36))
    for case in cases:
        if result(scans[0],*case) != result(scans[1],*case):
            raise ValueError(f"parser divergence: {case!r}")
    return len(cases)


def run(root, work, old, new, source, old_dylib):
    root.mkdir(parents=True,exist_ok=False)
    lib_paths = [old_dylib or work/"build/libbender.dylib", new.parent/"libbender.dylib"]
    if digest(lib_paths[0])==digest(lib_paths[1]) or digest(old)==digest(new):
        raise ValueError("expected pre-change and changed libraries")
    checked = differential(lib_paths)
    settings = dict(BENDER_NO_PROFILE="1", BENDER_TIMESLICE="1", BENDER_NATIVE_EXECUTORS="1",
                    BENDER_ROOT_TURN_REUSE="1", BENDER_TOOLS=str(work/"tools"), BENDER_NATIVE_SCALAR_STRIPS="1",
                    JULIA_NUM_THREADS="1", OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1", VECLIB_MAXIMUM_THREADS="1")
    env = dict({k:v for k,v in os.environ.items() if not k.startswith(("BENDER_","JANET_","PI_"))},**settings)
    src = source.read_text()
    if src.count("\n(main)\n") != 1:
        raise ValueError("unexpected suite source")
    path = root/"parse.ben"
    expected = json.loads((work/"bench/micro/aot/results-2026-12-01.json").read_text())["validation"]["vm"]["values"]["parse_integers"]
    calls = 64
    body = f'\n(timeit "parse64" (fn [] (repeat {calls} (assert (= {expected} (parseintperf 1000)))) 1))\n'
    path.write_text(src.replace("\n(main)\n",body))
    image = root/"parse"
    emit = [work/"build/bender","--aot",path,"--native","--no-auto-pgo","-c","-o",image]
    commands = [emit]
    start = time.perf_counter()
    with (root/"build.log").open("w") as log:
        subprocess.run(emit,cwd=work,env=env,stdout=log,stderr=log,check=True)
        for arm,lib in (("old",old),("new",new)):
            cmd=["cc","-O3","-fwrapv","-fno-math-errno","-fno-trapping-math","-ffp-contract=off",
                 "-DBENDER_AOT_NATIVE_INIT","-Ibuild","-Isrc/include",image.with_suffix(".c"),
                 root/"parse-native/native.c",lib,"-lm","-lpthread","-o",root/arm]
            commands.append(cmd)
            subprocess.run(cmd,cwd=work,env=env,stdout=log,stderr=log,check=True)
    build_s = time.perf_counter()-start
    blocks = []
    for i in range(10):
        block = {}
        for a in (("old","new") if i%2==0 else ("new","old")):
            start=time.perf_counter()
            p = subprocess.run([root/a],cwd=work,env=env,text=True,capture_output=True,check=True)
            wall=time.perf_counter()-start
            tag, name, elapsed = p.stdout.strip().split(",")
            if (tag,name)!=("bender","parse64") or not 0<float(elapsed)<60000:
                raise ValueError(p.stdout)
            block[a] = dict(kernel_ms=float(elapsed)/calls,wall_s=wall)
        blocks.append(block)
    ratios=[b["new"]["kernel_ms"]/b["old"]["kernel_ms"] for b in blocks]
    summary=dict(old_ms=median(b["old"]["kernel_ms"] for b in blocks), new_ms=median(b["new"]["kernel_ms"] for b in blocks),
                 paired_ratio=geometric_mean(ratios), faster_pairs=sum(r<1 for r in ratios))
    receipt=dict(authorship="AI-authored short hex scan screen",summary=summary,build_s=build_s,
                 checked=checked,settings=settings,blocks=blocks,expected=expected,
                 commands=[list(map(str,c)) for c in commands],sha256={str(p):digest(p) for p in
                     (*lib_paths,old,new,source,path,image.with_suffix(".c"),root/"parse-native/native.c",root/"old",root/"new")})
    (root/"results.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print(checked,summary)


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ("new_output","workspace","old_archive","new_archive","suite_source"):
        p.add_argument(arg,type=Path)
    p.add_argument("--old-dylib",type=Path,help="pre-change shared library (default: WORKSPACE/build/libbender.dylib)")
    a=p.parse_args()
    run(*(v.resolve() if v else None for v in vars(a).values()))
