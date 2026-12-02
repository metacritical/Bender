"""AI-authored identity gate: same bytecode words, different numeric constant-pool bits."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import struct
from types import SimpleNamespace


def check(exe,out):
    out.mkdir(mode=0o700,parents=True,exist_ok=False)
    source=out/"poly.ben"
    args=SimpleNamespace(file=source,threshold=1,calls=3,numbers=["2"],cache_dir=out/"cache")
    tools=runpy.run_path(str(exe))
    os.environ["BENDER_JIT"]="clang"
    rows=[]
    words=[]
    for idx,v in enumerate((1.25,1.5,1.25)):
        source.write_text(f"(fn [x] (+ (* x x) {v}))\n")
        def capture(unit,job,inc):
            if idx==2:
                raise ValueError("expected a hit for the original constant")
            m,=re.findall(rb"static const uint32_t nx_1_words\[\] = \{([^}]+)\};",unit)
            words.append(m)
            return tools["compile_unit"](unit,job,inc)
        # The ordinary compiler for the publishable misses can use a pinned
        # recipe (rather than this observation hook). Observe the emitter in
        # an independent cache-off run when capturing exact words.
        if idx<2:
            no_cache=SimpleNamespace(**(vars(args)|{"cache_dir":None}))
            probe=tools["launch"](no_cache,capture)
            assert probe["status"]=="installed"
        r=tools["launch"](args) if idx<2 else tools["launch"](args,capture)
        assert r["number_bits"]==struct.pack(">d",4+v).hex() and r["native_return_exits"]==2,r
        assert r["cache_status"]==("miss" if idx<2 else "hit") and r["compiler_invocations"]==int(idx<2),r
        rows.append({k:r[k] for k in ("cache_status","cache_key","compiler_invocations","number_bits","entries","native_return_exits")})
    assert words[0]==words[1] and rows[0]["cache_key"]==rows[2]["cache_key"]!=rows[1]["cache_key"]
    info=dict(authorship="AI-authored constant-only invalidation check",bytecode_words=words[0].decode(),
              words_sha256=hashlib.sha256(words[0]).hexdigest(),runs=rows)
    (out/"receipt.json").write_text(json.dumps(info,indent=2)+"\n")
    print([r["cache_status"] for r in rows],words[0].decode())


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("exe",type=Path)
    p.add_argument("output",type=Path)
    a=p.parse_args();check(a.exe.resolve(),a.output.resolve())
