"""AI-authored shared-OpenBLAS diagnostics on the unchanged randmatmul function."""
import argparse
import itertools
import json
import os
from pathlib import Path
import runpy
from statistics import median
import subprocess
import sys

HERE = Path(__file__).resolve().parent
MICRO = HERE.parents[1]
sys.path.insert(0, str(MICRO))
from refresh import ROOT, CONTROLS, JULIA
from refresh_inputs import sha


def run(panel, out):
    out.mkdir(parents=True, exist_ok=False)
    suite = json.loads((panel / "receipt.json").read_text())
    matrix = MICRO / "matrix-index"
    src = MICRO / "upstream/bender/perf.ben"
    assert sha(src) == suite["source_sha256"]["bender"]
    expected = suite["bender_checks"]["matrix_multiply"]
    driver = runpy.run_path(str(matrix / "dgemm-phases.py"))["DRIVER"]
    assert driver.count("251.759215809403") == 1
    driver = driver.replace("251.759215809403", expected)
    prog = out / "phase.ben"
    text = src.read_text()
    assert text.count("\n(main)\n") == 1
    prog.write_text(text.replace("\n(main)\n",
                    '\n(if (os/getenv "BENDER_MATRIX_DUMP") (randmatmul 1000) (do\n' + driver + "))\n"))
    vm = ROOT / "build/bender"
    adapter = panel / "openblas64.dylib"
    assert sha(Path(suite["openblas"]["path"])) == suite["openblas"]["sha256"]
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JULIA_", "MATRIX_"))}
    env.update(CONTROLS, BENDER_TOOLS=str(ROOT / "tools"), BENDER_NATIVE_EXECUTORS="1",
               MATRIX_BLAS_BACKEND=str(adapter), MATRIX_DATA=str(out), XDG_CACHE_HOME=str(out / "cache"))

    def call(args, **settings):
        return subprocess.run(args, env=env | settings, capture_output=True, text=True,
                              cwd=ROOT, timeout=180, check=True)

    for name in ("clock", "witness"):
        call(["cc", "-O2", "-dynamiclib", matrix / f"dgemm-{name}.c", "-o", out / f"{name}.dylib"])
    commands = {"vm": [vm, prog]}
    for name, switch in (("off", "0"), ("on", "1")):
        app = out / name
        call([vm, "--aot", prog, "--native", "--no-auto-pgo", "-o", app], BENDER_NATIVE_FILL_PRIMITIVES=switch)
        commands[name] = [app]
    hashes = {}
    for name, command in commands.items():
        data = out / f"{name}.bin"
        call(command, BENDER_MATRIX_DUMP=str(data), BENDER_BLAS_LIB=str(out / "witness.dylib"))
        assert data.stat().st_size == 24_000_000
        hashes[name] = sha(data)
    assert len(set(hashes.values())) == 1
    raw = (out / "vm.bin").read_bytes()
    for i, name in enumerate(("a", "b", "product")):
        (out / name).write_bytes(raw[8_000_000 * i:8_000_000 * (i+1)])
    del commands["vm"]
    commands["julia"] = [*JULIA, matrix / "dgemm-phases.jl"]
    blocks = []
    for order in itertools.permutations(commands):
        block = {}
        for name in order:
            output = out / ("julia-output" if name == "julia" else "bender-output")
            output.unlink(missing_ok=True)
            p = call(commands[name], BENDER_BLAS_LIB=str(out / "clock.dylib"))
            assert output.read_bytes() == raw[16_000_000:]
            ordinary = [list(map(float, l.split()[1:])) for l in p.stdout.splitlines() if l.startswith("ordinary ")]
            blas = [int(l.split()[1]) / 1e6 for l in p.stderr.splitlines() if l.startswith("blas-ns ")]
            assert len(ordinary) == 6 and len(blas) == (6 if name == "julia" else 12)
            warm = []
            for i, sample in enumerate(ordinary[1:], 1):
                total = sample[0]
                multiply = sample[1] if name == "julia" else blas[i]
                warm.append(dict(total_ms=total, multiply_ms=multiply, other_ms=total-multiply,
                                 same_inputs_blas_ms=blas[-6+i]))
            block[name] = warm
        blocks.append(block)
    summary = {name: {key: median(median(s[key] for s in b[name]) for b in blocks)
                      for key in blocks[0][name][0]} for name in commands}
    report = {"authorship": "AI-authored unscored decomposition and full-product witness",
              "suite_sha256": sha(panel / "receipt.json"), "blas": suite["openblas"],
              "adapter_sha256": sha(adapter), "source_sha256": sha(src), "matrix_dump_sha256": hashes,
              "initial_zero_bytes_checked": 8_000_000, "input_and_output_bytes_checked": len(raw),
              "blocks": blocks, "summary": summary}
    (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")
    print(summary)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("panel", type=Path)
    p.add_argument("out", type=Path)
    a = p.parse_args()
    run(a.panel.resolve(), a.out.resolve())
