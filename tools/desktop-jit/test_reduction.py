"""AI-authored live closed-loop admission, same-result and fallback checks."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

REPO=Path(__file__).resolve().parents[2]


def test(exe):
    template=(REPO/"examples/desktop-jit/reciprocal-squares.ben").read_text()
    def launch(path,args,total=4,mode="clang",good=True):
        p=subprocess.run([exe,"--threshold","1","--calls",str(total),path,*map(str,args)],
                         env=dict(os.environ,BENDER_JIT=mode),capture_output=True,text=True,timeout=30)
        if not good:
            assert p.returncode!=0 and not p.stdout,(p.stdout,p.stderr)
            return
        assert p.returncode==0,p.stderr
        return json.loads(p.stdout)
    with tempfile.TemporaryDirectory() as tmp:
        f=Path(tmp)/"range.ben"
        for term,args,expected in [
            ("(/ 1.0 (* i i))",(1,10001,0),1.6448340718480652),
            ("(/ 1.0 (* i i))",(1,1,-0.),-0.),
            ("(/ 1.0 (* i i))",(0,201,0),float("inf")),
            ("(+ (* i i) z)",(0,404,2),2.+sum(i*i+2 for i in range(404))),
            ("(if (< i 100) (* i 3) (- z i))",(0,555,5),5.+sum(i*3 if i<100 else 5-i for i in range(555))),
        ]:
            f.write_text(template.replace("(/ 1.0 (* i i))",term))
            ref=launch(f,args,mode="")
            on=launch(f,args)
            bits=struct.pack(">d",expected).hex()
            assert on["number_bits"]==ref["number_bits"]==bits and ref["status"]=="off",(on,ref)
            assert on["status"]=="installed" and on["first_native_call"]==2 and on["entries"]>=3,on
        f.write_text(template)
        for values in ((-1,1,0),(2,1,0),(1.25,3,0),(0,1000001,0),(1,100000,0)):
            launch(f,values,total=6000 if values[-2]==100000 else 4,good=False)
        for a,b in [("(var s z)","(var s a)"),("(var s z)","(var a z)"),
                    ("(for i a b","(for a a b"),("(for i a b","(for i z b"),
                    ("(for i a b","(for i b a"),("(+= s ","(+= i "),("(+= s ","[+= s "),
                    ("(/ 1.0 (* i i))","(do (set b 1) 2)"),("(/ 1.0 (* i i))","(ev/yield)"),
                    ("(/ 1.0 (* i i))","(while true i)")]:
            f.write_text(template.replace(a,b));launch(f,(1,4,0),good=False)
    print("live reduction: 5 on/off results, bounds and mutation/escape rejections passed")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("exe",type=Path)
    test(p.parse_args().exe.resolve())
