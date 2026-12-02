"""AI-authored full-input/full-product parity check for native admission versus VM fill."""
import argparse
import json
from pathlib import Path
import runpy

HERE=Path(__file__).resolve().parent
m=runpy.run_path(str(HERE/"build.py"))


def run(images,selection,archive,vm):
    out=selection/"dgemm"
    out.mkdir()
    src=(images/"perf.ben").read_text()
    prog=out/"check.ben"
    prog.write_text(m["replace_once"](src,"\n(main)\n",'\n(printf "check,%.17g" (randmatmul 1000))\n'))
    image=out/"check.c"
    emit=[vm,m["REPO"]/"tools/mkimage.ben",prog,"--native",images/"candidate-native/native-names.txt",image]
    binary=out/"check"
    link=m["link_command"](binary,image,selection/"candidate.c",archive)
    lib=out/"witness.dylib"
    proxy=["cc","-O2","-dynamiclib",HERE/"dgemm-witness.c","-o",lib]
    for i,cmd in enumerate([emit,link,proxy]):
        m["run"](cmd,m["SETTINGS"],out/f"build-{i}.log")
    snapshots={}
    oracle=json.loads((HERE.parent/"aot/results-2026-12-01.json").read_text())["validation"]["vm"]["values"]["matrix_multiply"]
    for mode in ("0","1"):
        data=out/f"mode-{mode}.bin"
        settings=dict(m["PROBE_SETTINGS"],BENDER_MATRIX_DUMP=str(data),BENDER_MICRO_VM_FILL=mode,
                      BENDER_BLAS_LIB=str(lib),VECLIB_MAXIMUM_THREADS="1",OPENBLAS_NUM_THREADS="1",OMP_NUM_THREADS="1")
        stdout=out/f"{mode}.out"
        with stdout.open("w") as f:
            m["run"]([binary],settings,out/f"{mode}.log",stdout=f)
        if stdout.read_text().strip()!=f"check,{oracle}" or data.stat().st_size!=24_000_000:
            raise ValueError(f"incorrect BLAS call: {mode}")
        snapshots[mode]=m["sha"](data)
    if (out/"mode-0.bin").read_bytes()!=(out/"mode-1.bin").read_bytes():
        raise ValueError("matrix bytes differ")
    receipt=dict(authorship="AI-authored unscored forwarding witness",first_product_element=oracle,identical_bytes=24_000_000,
                 checked_initial_zero_bytes=8_000_000,sha256=snapshots,commands=[list(map(str,c)) for c in [emit,link,proxy]])
    (out/"checks.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print(oracle,snapshots)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("images","selection","archive","vm"):
        p.add_argument(name,type=Path)
    a=p.parse_args()
    run(*(v.resolve() for v in vars(a).values()))
