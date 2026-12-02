"""AI-authored same-DSO scheduler sensitivity screen, and independent sampled attribution."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import runpy
import shutil
from statistics import mean, median, stdev
import subprocess
from types import SimpleNamespace

HERE=Path(__file__).resolve().parent
REPO=HERE.parents[3]
BUDGETS=(100,200,400,1600,1000000,0)
CLANG="/usr/bin/clang"
SEGMENTS=("native exit to outbound swap","outbound swap and scheduler to inbound swap","inbound swap to run_vm",
          "VM resume to revalidation","revalidation","post-validation to native entry","retry latch and strip guards")


def julia_control():
    command=[shutil.which("julia"),"--startup-file=no","-t1",str(HERE.parent/"reduction.jl"),
             "100001","1024","3ffa519be5fbb345"]
    result=subprocess.check_output(command,text=True,env=dict(os.environ,JULIA_NUM_THREADS="1"))
    fields=dict(line.split() for line in result.splitlines())
    assert fields["bits"]=="3ffa519be5fbb345" and float(fields["kernel_ms"])>0
    return dict(command=command,**fields)


def once(src,old,new):
    if src.count(old)!=1:
        raise ValueError(f"unexpected anchor count {src.count(old)}: {old}")
    return src.replace(old,new)


def main(out,build,compile_only,existing):
    out.mkdir(parents=True,exist_ok=existing)
    template=(build/"c/bender.c").read_text()
    package=build/"desktop-jit"
    # Do not accidentally profile a different emitter from the recorded checkout.
    for path in (REPO/"tools/native-scalar-strip.ben",REPO/"tools/jit-executor-unit.ben",REPO/"tools/desktop-jit/front.ben"):
        assert path.read_bytes()==(package/path.relative_to(REPO)).read_bytes(),path
    cmds=[]
    results={}
    for witness in (True,False):
        mode="witness" if witness else "timing"
        root=out/mode
        root.mkdir(exist_ok=existing)
        if not existing:
            for name in ("include","tools"):
                (root/name).symlink_to(package/name)
        runtime=once(template,"bender_vm.quantum_remaining = BENDER_QUANTUM_BUDGET;",
                     "bender_vm.quantum_remaining = screen_budget;")
        runtime=once(runtime,"int32_t used = BENDER_QUANTUM_BUDGET - bender_vm.quantum_remaining;",
                     "int32_t used = screen_budget - bender_vm.quantum_remaining;")
        runtime="static int screen_budget = 200;\n"+runtime+"""
void bender_screen_set(int q) {
    if (bender_vm.fiber || bender_vm.stackn) abort();
    screen_budget=q ? q : BENDER_QUANTUM_BUDGET;
    bender_vm.quantum=(q!=0);
}
uint64_t bender_screen_tasks(void) { return bender_lane_probe_self()->tasks_run; }
"""
        if witness:
            anchor="/* src/core/vm.c */"
            runtime=once(runtime,anchor,'#include "witness.h"\n'+anchor)
            for step,site in [
                (1,"        bender_fiber_ctx_swap(&fiber->ctx, fiber->resume_ctx);"),
                (2,"    bender_fiber_ctx_swap(caller_ctx, &fiber->ctx);"),
                (4,"                if ((ndef_->native_verified != ndef_->native_code || \\"),
                (5,"                uint32_t *npc = pc; \\")]:
                runtime=once(runtime,site,f' bender_screen_mark({step});'+(' \\' if step in (4,5) else '')+'\n'+site)
            site="static BenderSignal run_vm(BenderFiber *fiber, Bender in) {"
            runtime=once(runtime,site,site+"\n    bender_screen_mark(3);")
        unit=root/"runtime.c"
        host=root/"host.c"
        source=once((REPO/"tools/desktop-jit/host.c").read_text(),
                    "    bender_gcunroot(leaf); bender_gcunroot(bender_wrap_table(env));",
                    '#include "screen.inc"\n    bender_gcunroot(leaf); bender_gcunroot(bender_wrap_table(env));')
        if not existing:
            unit.write_text(runtime);host.write_text(source)
        else:
            assert unit.read_text()==runtime and host.read_text()==source
        cmd=[CLANG,"-O2","-std=c99","-fno-fast-math","-ffp-contract=off","-fwrapv","-fno-math-errno",
             "-fno-trapping-math","-fvisibility=hidden","-fPIC","-DBENDER_NATIVE_EXECUTORS","-Isrc/include",
             "-Isrc/conf","-Isrc/core","-Itools/desktop-jit",f"-I{HERE}",*(["-DSCREEN_WITNESS"] if witness else []),
             unit,host,"-Wl,-export_dynamic","-lm","-lpthread","-o",root/"host"]
        cmds.append(list(map(str,cmd)))
        if not existing:
            with (root/"build.log").open("w") as f:
                subprocess.run(cmd,cwd=REPO,stdout=f,stderr=f,check=True)
        if compile_only:
            continue
        launcher=runpy.run_path(str(build/"bender-jit"))
        launch=launcher["launch"]; launch.__globals__["PACKAGE"]=root
        def compile_dso(raw,private,include):
            (root/"emitted.c").write_bytes(raw)
            if witness:
                text=raw.decode()
                text="extern void bender_screen_mark(int);\n"+text
                text=once(text,"NX_ENTRY();","NX_ENTRY(); bender_screen_mark(6);")
                old=re.findall(r"if \(bender_native_poll_visible\(&nxss_view_, 1\)\) NX_EXIT\(\d+,BENDER_NATIVE_INTERRUPT\);",text)
                if len(old)!=1:
                    raise ValueError("expected one specialized terminal poll")
                text=once(text,old[0],old[0].replace(" NX_EXIT"," { bender_screen_mark(0); NX_EXIT")+" }")
                text=once(text,"int32_t nxss_cap_ = 128;","bender_screen_mark(7);\nint32_t nxss_cap_ = 128;")
                raw=text.encode()
            artifact=launcher["compile_unit"](raw,private,include)
            (root/"compiled.sha256").write_text(hashlib.sha256(artifact.read_bytes()).hexdigest()+"\n")
            (root/"unit.asm").write_bytes(subprocess.check_output(["/usr/bin/otool","-tvV",artifact]))
            return artifact
        os.environ["BENDER_JIT"]="clang"
        args=SimpleNamespace(file=REPO/"examples/desktop-jit/reciprocal-squares.ben",threshold=1,calls=3,
                             numbers=["1","100001","0"])
        before=None if witness else julia_control()
        load_before=os.getloadavg()
        r=launch(args,compile_dso)
        load_after=os.getloadavg()
        after=None if witness else julia_control()
        if r["status"]!="installed" or r["number_bits"]!="3ffa519be5fbb345":
            raise ValueError(r)
        r["compiler_callback_with_listing_ms"]=r.pop("compile_link_ms")
        blocks=[]
        rounds,repeats=(1,37) if witness else (12,192)
        for k in range(rounds):
            block={}
            for q in ((200,) if witness else BUDGETS):
                ms,entries,tasks,returns=r.pop(f"sample_{k}_{q}").split()
                parks=(100000-1)//(q-1) if q else 0
                if int(tasks)!=int(entries) or int(entries)!=repeats*(1+parks) or int(returns)!=repeats:
                    raise ValueError((q,parks,entries,tasks,returns))
                block[q]=dict(ms=float(ms),entries=int(entries),tasks=int(tasks),returns=int(returns),parks_per_call=parks)
            blocks.append(block)
        item=dict(initial_call=r,blocks=blocks,repeats=repeats,
                  load_before=load_before,load_after=load_after,
                  compiled_sha256=(root/"compiled.sha256").read_text().strip(),
                  assembly_sha256=hashlib.sha256((root/"unit.asm").read_bytes()).hexdigest(),
                  emitted_sha256=hashlib.sha256((root/"emitted.c").read_bytes()).hexdigest())
        if witness:
            assert int(r["strip_expiries"])==repeats*502 and int(r["sampled"])==(repeats*502+126)//127
            item.update(sampled_segment_ns=dict(zip(SEGMENTS,map(float,r["segments_ns"].split()),strict=True)))
        else:
            summary={}
            for q in BUDGETS:
                sample=[b[q]["ms"] for b in blocks]
                delta=[b[200]["ms"]-b[q]["ms"] for b in blocks]
                half=2.201*stdev(delta)/math.sqrt(len(delta))
                summary[q]={"median_ms":median(sample),"mean_paired_saving_ms":mean(delta),
                            "paired_interval_ms":[mean(delta)-half,mean(delta)+half]}
            item["summary"]=summary
            item["julia_bracketing_controls"]=[before,after]
            # Pre-specified sensitivity fit, metered arms only. A changed
            # strip partition is part of this slope, not scheduler CPU time.
            metered=[q for q in BUDGETS if q]
            slopes=[]
            for block in blocks:
                x=[block[q]["parks_per_call"] for q in metered]
                y=[1e6*block[q]["ms"] for q in metered]  # ns per invocation
                xm,ym=mean(x),mean(y)
                slopes.append(sum((a-xm)*(b-ym) for a,b in zip(x,y))/sum((a-xm)**2 for a in x))
            half=2.201*stdev(slopes)/math.sqrt(len(slopes))
            item["metered_fit_ns_per_additional_park"]=dict(blocks=slopes,mean=mean(slopes),
                interval=[mean(slopes)-half,mean(slopes)+half])
        results[mode]=item
    if compile_only:
        return
    assert results["timing"]["emitted_sha256"]==results["witness"]["emitted_sha256"]
    receipt=dict(authorship="AI-authored diagnostic only; alternative budgets change service cadence",
                 host=platform.platform(),clang=subprocess.check_output([CLANG,"--version"],text=True).splitlines()[0],
                 base=subprocess.check_output(["git","rev-parse","HEAD"],cwd=REPO,text=True).strip(),
                 runtime_sha256=hashlib.sha256(template.encode()).hexdigest(),commands=cmds,results=results)
    with (out/"results.json").open("x") as f:
        json.dump(receipt,f,indent=2);f.write("\n")
    print(results["timing"]["summary"]);print(results["witness"]["sampled_segment_ns"])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path)
    p.add_argument("--build",type=Path,default=REPO/"build",help="matching make desktop-jit build")
    p.add_argument("--compile-only",action="store_true")
    p.add_argument("--use-existing",action="store_true",help="use scratch hosts built by --compile-only")
    a=p.parse_args()
    main(a.output.resolve(),a.build.resolve(),a.compile_only,a.use_existing)
