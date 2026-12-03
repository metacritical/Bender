"""AI-authored matched runtime screen using the sealed cumulative eight-row image."""
import argparse
import json
from pathlib import Path
from statistics import median
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from panel import check_inputs, checked_rows, verify_installation
from panel_build import sha

ARM = "combined_amortized_mandel_fib_frame_array_regions"


def screen(panel, out):
    out.mkdir(parents=True, exist_ok=False)
    r = json.loads((panel / "results.json").read_text())
    root, env = Path(r["cwd"]), r["shared_environment"]
    build, dg = r["builds"][ARM], r["dgemm"]["snapshots"][ARM]
    for hashes in [build["sha256"], dg["build"]["sha256"], *(
            r[k]["sha256"] for k in ("amortized_matrix_module", "normal_module", "small_module"))]:
        check_inputs(hashes)
    cc = build["link"]["command"][0]
    flags = ["-O2", "-g", "-std=c99", "-fPIC", "-fvisibility=hidden",
             "-DBENDER_NATIVE_EXECUTORS", "-Isrc/include", "-Isrc/conf"]
    src = (root / "build/c/bender.c").read_text()
    line = "return (double)(big >> (64 - 52)) * 0x1p-52;"
    assert src.count(line) == 1
    bins, offline = {}, {}

    def run(args, **settings):
        return subprocess.run(args, cwd=root, env={**env, **settings}, capture_output=True,
                              text=True, check=True, timeout=180)

    for arm in ("stock", "scale"):
        d = out / arm
        d.mkdir()
        t = time.monotonic()
        (d / "rt.c").write_text(src if arm == "scale" else
                                src.replace(line, "return ldexp((double)(big >> (64 - 52)), -52);"))
        run([cc, *flags, "-c", d / "rt.c", "-o", d / "rt.o"])
        run([cc, *flags, "-frounding-math", HERE / "check.c", d / "rt.o", "-o", d / "check"])
        run([d / "check"])
        for b, name in ((build, "suite"), (dg["build"], "dgemm")):
            cmd = list(b["link"]["command"])
            cmd[cmd.index(str(root / "build/libbender.a"))] = d / "rt.o"
            cmd[-1] = d / name
            run(cmd)
        offline[arm] = (time.monotonic() - t) * 1000  # includes oracle build and run
        bins[arm] = d / "suite"
        v = run([bins[arm]], BENDER_MICRO_CHECK_FILE=str(d / "printed"))
        verify_installation(arm, v.stderr, build)
        ref = r["suite_checks"]["vm_reference"]
        assert checked_rows(arm, v.stdout, "check", True) == ref["values"]
        assert sha(d / "printed") == ref["print_sha256"]
        run([d / "dgemm"], **{**dg["env_overrides"], "BENDER_MATRIX_DUMP": str(d / "matrix")})
        assert sha(d / "matrix") == r["dgemm"]["snapshots"]["vm_reference"]["sha256"]
    blocks = []
    for i in range(12):
        block = {}
        for arm in (list(bins) if i % 2 == 0 else reversed(bins)):
            start = time.monotonic()
            p = run([bins[arm]])
            ms = 1000 * (time.monotonic() - start)
            verify_installation(arm, p.stderr, build)
            block[arm] = {k: float(v) for k, v in checked_rows(arm, p.stdout, "bender").items()}
            block[arm]["process_ms"] = ms
        blocks.append(block)
    summary = {}
    for k in blocks[0]["stock"]:
        ratios = [b["scale"][k] / b["stock"][k] for b in blocks]
        summary[k] = {**{a: median(b[a][k] for b in blocks) for a in bins},
                      "paired_ratio": median(ratios), "wins": sum(t < 1 for t in ratios)}
    result = {"authorship": "AI-authored isolated runtime screen", "blocks": blocks, "summary": summary,
              "amalgamation_sha256": sha(root / "build/c/bender.c"), "panel_sha256": sha(panel / "results.json"),
              "executables": {a: sha(b) for a, b in bins.items()}, "offline_build_and_check_ms": offline}
    (out / "receipt.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("panel", type=Path)
    p.add_argument("out", type=Path)
    a = p.parse_args()
    screen(a.panel.resolve(), a.out.resolve())
