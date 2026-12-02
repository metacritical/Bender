"""AI-authored live-JIT integration gates; no source or guest flags grant test authority."""
import argparse
import json
import os
from pathlib import Path
import runpy
import struct
import subprocess
import tempfile
from types import SimpleNamespace


def test(exe):
    repo=Path(__file__).resolve().parents[2]
    runner=runpy.run_path(str(exe))
    launch=runner["launch"]
    real=runner["compile_unit"]
    summary={}
    with tempfile.TemporaryDirectory(prefix="jit-controls-") as tmp:
        root=Path(tmp)
        source=root/"test.ben"
        poly=(repo/"examples/desktop-jit/polynomial.ben").read_text()
        args=SimpleNamespace(file=source,threshold=2,calls=7,numbers=["2","3"])
        def invoke(label, form=poly, nums=("2","3"), mode="clang", compiler=real):
            source.write_text(form); args.numbers=list(nums)
            os.environ["BENDER_JIT"]=mode
            result=launch(args,compiler)
            summary[label]=result
            return result
        def bits(x):
            return struct.pack(">d",x).hex()
        def no_cc(*_):
            raise AssertionError("unexpected compiler invocation")
        def saved(unit, parent, inc):
            (root/"saved.c").write_bytes(unit)
            return real(unit,parent,inc)
        def quiet(r,status):
            assert r["status"]==status and r["entries"]==r["ops"]==r["native_return_exits"]==0,r
        on=invoke("on",compiler=saved)
        assert on["number_bits"]==bits(21) and on["status"]=="installed",on
        assert on["first_native_call"]==3 and on["entries"]==on["native_return_exits"]==5 and on["ops"]==30,on
        off=invoke("off",mode="",compiler=no_cc)
        quiet(off,"off"); assert off["number_bits"]==on["number_bits"]
        quiet(invoke("unknown",mode="other",compiler=no_cc),"unsupported-backend")
        args.threshold=args.calls
        quiet(invoke("cold",compiler=no_cc),"cold")
        args.threshold=2
        # Branch is a valid interpreter input, but not a straight-line native leaf.
        for a in (-1,1):
            r=invoke(f"branch-{a}","(fn [x] (if (> x 0) (* x 2) (- x 1)))",[str(a)],compiler=no_cc)
            quiet(r,"emitter-refusal")
            assert r["number_bits"]==bits(2*a)
        r=invoke("compare","(fn [x] (< x 1))",["0"],compiler=no_cc)
        quiet(r,"emitter-refusal"); assert r["result"]=="true"
        for label,arg,expected in (("minus-zero","-0.0",-0.0),("subnormal","5e-324",5e-324),("overflow","1e308",1e308)):
            factor="2" if label=="overflow" else "1.0"
            r=invoke(label,f"(fn [x] (* (* (* x {factor}) {factor}) {factor}))",[arg])
            assert r["status"]=="installed" and r["native_return_exits"]==5,r
            assert r["number_bits"]==bits(float("inf") if label=="overflow" else expected),r
        def failed(*_):
            raise runner["CompileError"]("simulated compiler rejection")
        quiet(invoke("compiler-failure",compiler=failed),"compiler-unavailable")
        def corrupt(_unit,parent,_inc):
            path=parent/"not-a-library";path.write_bytes(b"not a library");return path
        quiet(invoke("invalid-image",compiler=corrupt),"load-failed")
        def wrong(mode):
            def cc(unit,parent,include):
                if mode=="getter":
                    data=b'__attribute__((visibility("default"))) int wrong(void){return 1;}\n'
                else:
                    code={"abi":"u.version++;","word":"words[0]^=1; n.words=words;",
                          "mask":"mask[0]=0; n.region_mask=mask;"}[mode]
                    # Same trusted generated code; corrupt just one prospective field.
                    data=unit.replace(b'DESKTOP_EXPORT_LEAF(1)',b'''
#define desktop_jit_unit original
DESKTOP_EXPORT_LEAF(1)
#undef desktop_jit_unit
__attribute__((visibility("default"))) const Unit *desktop_jit_unit(void) {
    static Unit u; static BenderNativeCode n; static uint32_t words[128]; static uint64_t mask[2];
    u=*original(); n=*u.code; memcpy(words,n.words,n.length*sizeof(*words)); u.code=&n;
''' + code.encode()+b'\nreturn &u; }\n')
                    assert data!=unit
                return real(data,parent,include)
            return cc
        for mode in ("getter","abi","word","mask"):
            r=invoke(f"wrong-{mode}",compiler=wrong(mode))
            quiet(r,"descriptor-refusal"); assert r["number_bits"]==bits(21)
        for i,form in enumerate(("(fn [x] [+ x 1])","[fn [x] (+ x 2)]","(fn [x] (ev/go x))",
                                 "(fn [x] (import io))","(fn [x x] x)","(fn [x] x) 42","(fn [x] z)",
                                 "(fn [x] "+"(+ 1 "*26+"x"+")"*27," "*4097)):
            source.write_text(form)
            p=subprocess.run([exe,source,"1"],capture_output=True,env=dict(os.environ,BENDER_JIT="clang"))
            assert p.returncode and b'first_native_call' not in p.stdout,(i,p)
        source.write_text(poly)
        for nums in (["0"],["nan","1"],["1","inf"]):
            p=subprocess.run([exe,source,*nums],capture_output=True)
            assert p.returncode,(nums,p)
        # A prelinked version of the exact same unit wins without even emitting
        # a JIT job. This variant exists only for the test.
        testpkg=root/"desktop-jit"; testpkg.mkdir()
        package=exe.parent/"desktop-jit"
        for name in ("include","tools","child.py"):
            (testpkg/name).symlink_to(package/name)
        cmd=["/usr/bin/clang","-O2","-fPIC","-std=c99","-fno-fast-math","-fwrapv","-ffp-contract=off",
             "-DBENDER_NATIVE_EXECUTORS","-I",package/"include","-I",repo/"src/core",
             repo/"tools/desktop-jit/host.c",package/"runtime.o","-Wl,-export_dynamic","-lm","-lpthread","-o",testpkg/"host"]
        launch.__globals__["PACKAGE"]=testpkg
        subprocess.run([*cmd,"-DDESKTOP_JIT_TEST_AOT",root/"saved.c"],check=True)
        r=invoke("existing-aot",compiler=no_cc)
        quiet(r,"aot-priority"); assert r["aot_entries"]=="7" and r["number_bits"]==bits(21),r
        subprocess.run([*cmd,"-DDESKTOP_JIT_TEST_GC"],check=True)
        r=invoke("gc-before-selection")
        assert r["entries"]==5 and r["number_bits"]==bits(21),r
    return summary


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe",type=Path)
    parser.add_argument("--receipt",type=Path)
    args=parser.parse_args()
    result=test(args.exe.resolve())
    if args.receipt:
        args.receipt.write_text(json.dumps(result,indent=2)+"\n")
    print(f"desktop JIT: {len(result)} execution controls plus grammar, arity and argument rejections passed")
