"""AI-authored all-row transfer screen from a verified cumulative smoke build.

This is a diagnostic A/B on the historical eight-row harness, not a new
canonical arm or the all-eight matched-demand parity gate.
"""

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
from compile import compile_native, compile_runtime, explain, regions
from panel import NAMES, check_inputs, checked_rows, verify_installation
from panel_build import LINK_FLAGS, sha

BASE = "combined_amortized_mandel_fib_frame"


def screen(smoke, out):
    r = json.loads((smoke / "smoke.json").read_text())
    assert r["mode"] == "unscored_smoke" and not r["blocks"]
    out.mkdir(parents=True, exist_ok=False)
    env, runtime = r["shared_environment"], Path(r["cwd"])
    b = r["builds"][BASE]
    check_inputs(b["sha256"])
    check_inputs(r["input_sha256"])
    oracle = r["suite_checks"]["vm_reference"]
    native_path = smoke / BASE / "native-selective.c"
    src = smoke / "combined_amortized/perf.ben"
    image = src.with_name("suite.c")
    cc = b["link"]["command"][0]
    offline = {}

    def run(args, label, **overrides):
        start = time.perf_counter()
        p = subprocess.run(
            args,
            cwd=runtime,
            env={**env, **overrides},
            capture_output=True,
            text=True,
            timeout=180,
            check=False,
        )
        ms = (time.perf_counter() - start) * 1000
        (out / (label + ".log")).write_text(p.stdout + p.stderr)
        if p.returncode:
            raise RuntimeError(f"{label}: {p.returncode}: {p.stderr[-900:]}")
        return p, ms

    _, offline["plan"] = run(
        [runtime / "build/bender", HERE / "sites.ben", runtime / "tools/callgraph.ben", src, out / "sites"],
        "plan",
    )
    sites = regions(out / "sites")
    assert [(s["function"], s["head"]) for s in sites] == [("qsort!", 12), ("qsort!", 17)]
    obj = out / "shared.o"
    amalg = runtime / "build/c/bender.c"
    (out / "runtime.c").write_text(compile_runtime(amalg.read_text(), sites))
    _, offline["runtime"] = run(
        [
            cc,
            "-std=c99",
            "-O2",
            "-g",
            "-fPIC",
            "-fvisibility=hidden",
            "-DBENDER_NATIVE_EXECUTORS",
            "-Isrc/include",
            "-Isrc/conf",
            "-c",
            out / "runtime.c",
            "-o",
            obj,
        ],
        "runtime",
    )
    commands = {"stock": r["commands"][BASE], "julia": r["commands"]["julia"]}
    golden = json.loads((HERE.parent / "vector-check.json").read_text())["sha256"]
    for arm in ("off", "on"):
        folder = out / arm
        folder.mkdir()
        native = folder / "native.c"
        native.write_text(compile_native(native_path.read_text(), sites, arm == "on"))

        def link(source, name, folder=folder, arm=arm, native=native):
            binary = folder / name
            _, offline[arm + "-" + name] = run(
                [
                    cc,
                    *LINK_FLAGS,
                    "-Ibuild",
                    "-Isrc/include",
                    source,
                    native,
                    obj,
                    "-lm",
                    "-lpthread",
                    "-o",
                    binary,
                ],
                arm + "-" + name + "-link",
            )
            return binary

        commands[arm] = [str(link(image, "suite"))]
        (vec_image,) = smoke.glob("mandel*/vectors/driver.c")
        driver = link(vec_image, "vectors")
        dest = folder / "check"
        dest.mkdir()
        run([driver], arm + "-vectors", AOT_VECTOR_OUT=str(dest))
        assert {f.name: sha(f) for f in dest.iterdir()} == golden
        driver = link(smoke / BASE / "witness/driver.c", "dgemm")
        matrix = folder / "matrix.bin"
        run(
            [driver],
            arm + "-dgemm",
            BENDER_BLAS_LIB=str(smoke / "dgemm-witness.dylib"),
            BENDER_MATRIX_DUMP=str(matrix),
        )
        assert (
            matrix.stat().st_size == 24000000
            and sha(matrix) == r["dgemm"]["snapshots"]["vm_reference"]["sha256"]
        )
        printed = folder / "print.bin"
        p, _ = run(commands[arm], arm + "-suite-check", BENDER_MICRO_CHECK_FILE=str(printed))
        assert checked_rows(arm, p.stdout, "check", True) == oracle["values"]
        assert printed.stat().st_size == oracle["print_bytes"] and sha(printed) == oracle["print_sha256"]
        verify_installation(arm, p.stderr, b)
    # Four balanced positions and first-order carryover, then reverse.
    arms = ["stock", "off", "on", "julia"]
    blocks = []
    for cycle in range(2):
        for shift in range(4):
            order = [arms[(shift + i) % 4] for i in (0, 1, 3, 2)]
            if cycle:
                order.reverse()
            samples = {}
            for arm in order:
                p, ms = run(commands[arm], f"{len(blocks) + 1}-{arm}")
                values = checked_rows(arm, p.stdout, "julia" if arm == "julia" else "bender")
                if arm != "julia":
                    verify_installation(arm, p.stderr, b)
                samples[arm] = {**{k: float(v) for k, v in values.items()}, "process_ms": ms}
            blocks.append({"order": order, "samples": samples})
    summary = {}
    for row in (*NAMES, "process_ms"):
        vals = {a: [b["samples"][a][row] for b in blocks] for a in arms}
        summary[row] = {
            "ms": {a: median(x) for a, x in vals.items()},
            "paired": {
                a: {
                    "ratio": median(x / y for x, y in zip(vals["on"], vals[a])),
                    "wins": sum(x < y for x, y in zip(vals["on"], vals[a])),
                }
                for a in ("stock", "off")
            },
        }
    check_inputs(b["sha256"])
    check_inputs(r["input_sha256"])
    result = {
        "authorship": "AI-authored historical suite screen; not a parity score",
        "runtime": r["runtime_git"],
        "plan": explain(sites),
        "blocks": blocks,
        "summary": summary,
        "checks": {
            "values": oracle["values"],
            "print_sha256": oracle["print_sha256"],
            "vectors": golden,
            "dgemm_sha256": sha(matrix),
        },
        "offline_ms": offline,
        "hashes": {a: sha(Path(commands[a][0])) for a in arms},
        "shared_object": sha(obj),
        "image": sha(image),
    }
    (out / "receipt.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("smoke", type=Path)
    p.add_argument("out", type=Path)
    a = p.parse_args()
    screen(a.smoke.resolve(), a.out.resolve())
