"""AI-authored Stage 1 application build regression. Run make test-wpo-notes."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"


def run(args, work, env):
    result = subprocess.run(args, cwd=work, env=env, capture_output=True, text=True,
                            stdin=subprocess.DEVNULL, timeout=120)
    if result.returncode:
        raise RuntimeError(f"{args}: {result.returncode}\n{result.stdout}\n{result.stderr}")
    return result.stdout, result.stderr


with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
    work = Path(tmp)
    (work / "ops.ben").write_text("""\
(defn increase [x]
  (+ x 5))
""")
    (work / "app.ben").write_text("""\
(import ./ops)
(defn choose [flag]
  (def result (if flag 9 false))
  result)
(defn before-zero [x] (< x 0))
(defn combine [left right] (+ left right))
(defn mask [bits] (band bits 255))
(assert (= 42 (mask (combine 40 2))))
(defn size-of [items] (length items))
(defn size-plus-one [x] (+ 1 (length [x x])))
(assert (= 2 (size-of "ab")))
(assert (= 3 (size-plus-one 5)))
(defn sum-array [a]
  (var s 0)
  (for i 0 (length a) (+= s (in a i)))
  s)
(defn fill-array [a]
  (for i 0 (length a) (put a i i))
  (length a))
(def data @[7 8 9])
(assert (= 24 (sum-array data)))
(assert (= 3 (fill-array data)))
(defn bounded []
  (var i 0)
  (while (< i 7) (++ i))
  i)
(print (ops/increase 7) ":" (choose false) ":" (bounded) ":" (before-zero -1))
""")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(XDG_CACHE_HOME=str(work / "cache"), BENDER_NO_PROFILE="1")
    build = [CLI, "build", "app.ben", "--wpo", "--no-pgo", "--no-jit", "-o", "app"]
    plain_out, plain_err = run(build, work, env)
    plain_run = run([work / "app"], work, env)
    assert plain_run[0] == "12:false:7:true\n"
    artifacts = {p.name: p.read_bytes() for p in (work / "app-native").iterdir() if p.is_file()}
    assert "native.c" in artifacts
    with_notes = dict(env, BENDER_WPO_NOTES="1")
    report_out, report_err = run(build, work, with_notes)
    assert run([work / "app"], work, with_notes) == plain_run
    assert plain_out == report_out
    assert plain_err == "".join(line for line in report_err.splitlines(keepends=True)
                                if not line.startswith("wpo-note"))
    assert "wpo-note" not in plain_err
    assert {p.name: p.read_bytes() for p in (work / "app-native").iterdir() if p.is_file()} == artifacts

    increase = next(line for line in report_err.splitlines()
                    if line.startswith("wpo-note ") and 'function="increase"' in line)
    assert re.search(r'source="[^"]*ops\.ben" .*pc=0 line=2 column=\d+ op=addim ', increase)
    assert "kind=numeric-operands proof=unguarded-slot-ssa:" in increase
    assert "slot 0=any (unguarded argument 1), immediate 5=number" in increase
    assert "generic operator dispatch" in increase and "boxed VM slots" in increase
    combine = next(line for line in report_err.splitlines() if 'function="combine"' in line)
    for name in ("left", "right"):
        assert f'argument "{name}" has uncertain numeric type' in combine, combine
    assert "Native binary64 addition requires a guard" in combine
    mask = next(line for line in report_err.splitlines() if 'function="mask"' in line)
    assert "exact signed 32-bit operands" in mask
    receiver = next(line for line in report_err.splitlines()
                    if line.startswith("wpo-note ") and 'function="size-of"' in line)
    assert "pc=0 " in receiver and "op=len kind=length-receiver " in receiver
    assert 'argument "items" has uncertain receiver type' in receiver
    assert "abstract method" in receiver and "boxed result" in receiver
    assert 'function="size-plus-one"' not in report_err
    loops = [line for line in report_err.splitlines() if "kind=length-loop-storage" in line]
    assert len(loops) == 2, loops
    assert 'function="sum-array"' in loops[0] and 'eligible guards=(:array)' in loops[0], loops
    assert 'function="fill-array"' in loops[1] and "op=put " in loops[1]
    assert "refused=storage-opcode" in loops[1] and "pc=" in loops[1]
    choose = next(line for line in report_err.splitlines()
                  if line.startswith("wpo-note ") and 'function="choose"' in line)
    assert "kind=mixed-scalar-join" in choose and "boolean|number" in choose
    assert "the original VM carries a boxed value" in choose
    comparison = next(line for line in report_err.splitlines()
                      if line.startswith("wpo-note ") and 'function="before-zero"' in line)
    assert "generic value comparison" in comparison
    assert 'function="bounded"' not in report_err
    assert report_err == run(build, work, with_notes)[1]

print("wpo notes: real Stage 1 import, original PC, proof limits and emitted artifact parity passed")
