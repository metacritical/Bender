"""AI-authored native-PGO trial. Train on the JIT's actual emitted unit; test held-out calls."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import runpy
import statistics
import subprocess
import time
from types import SimpleNamespace


HERE=Path(__file__).resolve().parent
REPO=HERE.parents[3]
CLANG="/usr/bin/clang"
TRAIN=[(1,10001,0.0,32),(128,30128,0.5,16),(0,1000,0.0,4)]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def oracle(lo,hi,z):
    import struct
    r=z
    for i in range(lo,hi):
        r+=1./(i*i) if i else float("inf")
    return struct.pack(">d",r).hex()


def run(out,build,prepare_only,existing):
    pkg=build/"desktop-jit"; include=pkg/"include"
    exe=build/"bender-jit"
    tools=runpy.run_path(str(exe))
    # Use the same public launcher for per-process live emission and selection.
    launch=tools["launch"]; read_child=runpy.run_path(str(pkg/"child.py"))
    flags=list(read_child["_FLAGS"])
    env=dict(PATH="/usr/bin:/bin",LANG="C",LC_ALL="C",HOME=str(out),TMPDIR=str(out),
             BENDER_LANES="0",BENDER_NO_PROFILE="1",BENDER_NATIVE_EXECUTORS="1",BENDER_TIMESLICE="1")
    os.environ["BENDER_JIT"]="clang"
    fixture=REPO/"examples/desktop-jit/reciprocal-squares.ben"
    out.mkdir(exist_ok=existing,parents=True)
    commands=[]
    def cmd(label,argv,extra=None,cwd=out):
        start=time.monotonic()
        p=subprocess.run(list(map(str,argv)),cwd=cwd,env=dict(env,**(extra or {})),capture_output=True,text=True)
        commands.append(dict(label=label,argv=list(map(str,argv)),exit=p.returncode,ms=1000*(time.monotonic()-start)))
        if p.returncode:
            raise RuntimeError(f"{label}: {p.stderr}\n{p.stdout}")
        return p.stdout
    def args(lo,hi,z,calls):
        return SimpleNamespace(file=fixture,numbers=[str(lo),str(hi),str(z)],threshold=1,calls=calls,cache_dir=None)
    source=out/"unit.c"
    paths={"plain":out/"plain.dylib","pgo":out/"pgo.dylib"}
    build_files=[exe,pkg/"host",pkg/"runtime.o",pkg/"child.py",fixture,REPO/"tools/desktop-jit/host.c",
                 *(p for p in sorted(include.iterdir()) if p.is_file())]
    if not existing:
        def capture(unit,job,inc):
            source.write_bytes(unit)
            return read_child["compile_unit"](unit,job,inc)
        r=launch(args(1,10001,0.,3),capture)
        if r["status"]!="installed" or r["native_return_exits"]!=2 or r["number_bits"]!=oracle(1,10001,0.):
            raise ValueError("capture did not exercise the real live code")
        # Same basename, options, headers and optimization level for both clang
        # stages. Link the instrumented object into a disposable training host;
        # never load a profiling-runtime constructor into the live JIT owner.
        compile_flags=[f for f in flags if f not in ("-dynamiclib","-undefined","dynamic_lookup")]
        cmd("instrument",[CLANG,*compile_flags,"-fprofile-instr-generate",f"-I{include}","-c","unit.c","-o","train.o"])
        host=out/"trainer"
        cmd("trainer",[CLANG,"-O2","-std=c99","-fno-fast-math","-ffp-contract=off","-fwrapv",
                       "-DBENDER_NATIVE_EXECUTORS","-DDESKTOP_JIT_TEST_AOT",f"-I{include}",f"-I{REPO}/src/core",
                       REPO/"tools/desktop-jit/host.c",pkg/"runtime.o",out/"train.o","-fprofile-instr-generate",
                       "-Wl,-export_dynamic","-lm","-lpthread","-o",host])
        raws=[]; observations=[]
        for i,(lo,hi,z,calls) in enumerate(TRAIN):
            raw=out/f"train-{i}.profraw"
            text=cmd(f"train-{i}",[host,fixture,"1",str(calls),out/"unused",str(lo),str(hi),str(z)],
                     {"LLVM_PROFILE_FILE":str(raw)},pkg)
            fields=dict(l.split(" ",1) for l in text.splitlines())
            if fields["number_bits"]!=oracle(lo,hi,z) or int(fields["aot_entries"])<calls or not raw.stat().st_size:
                raise ValueError(fields)
            observations.append(dict(args=[lo,hi,z],calls=calls,result_bits=fields["number_bits"],
                                     native_entries=int(fields["aot_entries"]),raw_sha256=sha(raw)))
            raws.append(raw)
        profdata=out/"training.profdata"
        cmd("merge",["/usr/bin/xcrun","llvm-profdata","merge",*raws,"-o",profdata])
        counts=cmd("show",["/usr/bin/xcrun","llvm-profdata","show","--all-functions","--counts",profdata])
        matches=re.findall(r"(?m)^  unit\.c:nx_1:\n    Hash: \S+\n    Counters: (\d+)\n    Function count: (\d+)$",counts)
        if len(matches)!=1 or int(matches[0][1])!=sum(obs["native_entries"] for obs in observations):
            raise ValueError("instrumented native entries do not match the actual training workload")
        (out/"training-counts.txt").write_text(counts)
        for a,path in paths.items():
            opt=[] if a=="plain" else [f"-fprofile-instr-use={profdata}","-Werror=profile-instr-out-of-date",
                                       "-Werror=profile-instr-unprofiled"]
            cmd(f"compile-{a}",[CLANG,*flags,*opt,f"-I{include}","unit.c","-o",path])
            (out/f"{a}.asm").write_text(cmd(f"asm-{a}",["/usr/bin/otool","-tvV",path]))
        metadata=dict(authorship="AI-authored native-PGO training on the actual JIT-emitted C",
                      platform=platform.platform(),compiler=cmd("compiler-version",[CLANG,"--version"]),
                      training=observations,commands=commands,source_sha256=sha(source),profdata_sha256=sha(profdata),
                      trained_function=dict(name="unit.c:nx_1",counters=int(matches[0][0]),entries=int(matches[0][1])),
                      build_inputs={str(p):sha(p) for p in build_files},
                      artifacts={k:dict(sha256=sha(p),bytes=p.stat().st_size) for k,p in paths.items()})
        (out/"build.json").write_text(json.dumps(metadata,indent=2)+"\n")
    else:
        metadata=json.loads((out/"build.json").read_text())
        assert metadata["source_sha256"]==sha(source) and metadata["profdata_sha256"]==sha(out/"training.profdata")
        assert all(metadata["artifacts"][k]["sha256"]==sha(p) for k,p in paths.items())
        assert metadata["build_inputs"]=={str(p):sha(p) for p in build_files}
    if prepare_only:
        print(metadata["artifacts"]);return
    def reuse(a):
        def select(unit,job,inc):
            if source.read_bytes()!=unit:
                raise RuntimeError("fresh JIT emission differs from the training unit")
            return paths[a]
        return select
    validation={}
    for lo,hi,z in ((1,1,-0.),(1,2,5e-324),(0,201,0.),(500000,500128,-1.5)):
        obs=[launch(args(lo,hi,z,3),reuse(a)) for a in paths]
        assert all(r["status"]=="installed" and r["number_bits"]==oracle(lo,hi,z) and r["first_native_call"]==2 for r in obs)
        assert all(obs[0][k]==obs[1][k] for k in ("entries","ops","native_return_exits"))
        validation[str((lo,hi,z))]=dict(bits=obs[0]["number_bits"],entries=obs[0]["entries"])
    blocks=[]
    calls=1025
    for i in range(10):
        block={}
        for a in (("plain","pgo") if i%2==0 else ("pgo","plain")):
            t=time.monotonic()
            r=launch(args(1,100001,0.,calls),reuse(a))
            wall=time.monotonic()-t
            assert r["number_bits"]=="3ffa519be5fbb345" and r["first_native_call"]==2
            assert r["native_return_exits"]==calls-1 and r["entries"]>=calls-1,r
            block[a]=dict(warm_ms=r["after_threshold_calls_ms"]/(calls-1),controller_ms=1000*wall,
                          load_lookup_ms=r["load_lookup_ms"],emit_ms=r["emit_ms"],entries=r["entries"],ops=r["ops"])
        assert all(block["plain"][k]==block["pgo"][k] for k in ("entries","ops"))
        blocks.append(block)
    lograt=[math.log(b["pgo"]["warm_ms"]/b["plain"]["warm_ms"]) for b in blocks]
    mu=statistics.mean(lograt);half=2.2622*statistics.stdev(lograt)/math.sqrt(len(lograt))
    summary=dict(warm_ms={a:statistics.median(b[a]["warm_ms"] for b in blocks) for a in paths},
                 ratio=math.exp(mu),interval=[math.exp(mu-half),math.exp(mu+half)],faster_pairs=sum(v<0 for v in lograt))
    receipt=dict(build=metadata,validation=validation,held_out_args=[1,100001,0.],calls=calls,blocks=blocks,summary=summary)
    with (out/"results.json").open("x") as f:
        json.dump(receipt,f,indent=2);f.write("\n")
    print(summary)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path)
    p.add_argument("--build",type=Path,default=REPO/"build")
    p.add_argument("--prepare-only",action="store_true")
    p.add_argument("--use-existing",action="store_true")
    a=p.parse_args();run(a.output.resolve(),a.build.resolve(),a.prepare_only,a.use_existing)
