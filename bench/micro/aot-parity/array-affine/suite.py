"""AI-authored serial eight-row Julia transfer screen, with shared DGEMM."""

import argparse
import json
import os
from pathlib import Path
import platform
import shlex
from statistics import median
import sys

sys.path[:0] = [str(path) for path in (Path(__file__).resolve().parent, Path(__file__).resolve().parents[2])]
from run import HERE, PERF, ROOT, MARKER
from refresh import CONTROLS, JULIA, NAMES, capture, read_rows
from refresh_inputs import sha


def run(out, blocks, experiment="array-affine"):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JULIA_"))}
    env.update(CONTROLS, BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(out / "cache"))

    def checked(args, log, **settings):
        row = capture(args, env | settings, timeout=180)
        (out / f"{log}.log").write_text(row["stdout"] + row["stderr"])
        if row["status"]:
            raise RuntimeError(f"{log}: exit {row['status']}")
        return row

    info = checked([*JULIA, "-e",
                    "using LinearAlgebra, OpenBLAS_jll; println(OpenBLAS_jll.libopenblas_path); "
                    "println(BLAS.get_config()); println(BLAS.get_num_threads())"], "julia-blas")
    lib, config, threads = info["stdout"].strip().splitlines()
    lib = Path(lib).resolve()
    assert lib.name in config and "[ILP64]" in config and threads == "1"
    adapter = out / "openblas64.dylib"
    cc = shlex.split(os.environ.get("CC", "cc"))
    offline = {"blas_adapter": checked([*cc, "-dynamiclib", "-O3", "-std=c99",
                                       "-I", lib.parents[1] / "include", HERE / "openblas64.c",
                                       lib, "-o", adapter], "blas-adapter")["wall_ms"]}
    env["BENDER_BLAS_LIB"] = str(adapter)
    vm = ROOT / "build/bender"
    julia_source = PERF.parents[1] / "julia/perf.jl"
    commands = {"julia": [*JULIA, julia_source]}
    fill = experiment == "fill-primitives"
    fusion = experiment == "format-fusion"
    if fusion:
        switch = "BENDER_NATIVE_FORMAT_FUSION"
    else:
        switch = "BENDER_NATIVE_FILL_PRIMITIVES" if fill else "BENDER_NATIVE_ARRAY_AFFINE"
    audits = {}
    for tier in ("ordinary", "full"):
        for enabled in ("off", "on"):
            name = f"{tier}-{enabled}"
            app = out / name
            if enabled == "off":
                settings = {switch: "0"}
            elif fusion:
                settings = {switch: "1"}
            else:
                settings = {}
            if tier == "full":
                settings["BENDER_NATIVE_EXECUTORS"] = "1"
            build = [vm, "--aot", PERF, "--native", "--no-auto-pgo"]
            built = checked([*build, "-o", app], name + "-build", **settings)
            native = out / f"{name}-native/native.c"
            if fusion:
                text = native.read_text()
                assert ("int nxhit_ = bender_native_format_push(" in text) == (enabled == "on")
            if fill:
                for helper in ("bender_native_f64_append", "bender_native_rng_draw"):
                    assert (f"int nxhit_ = {helper}(" in native.read_text()) == (enabled == "on")
                audit = out / f"{name}-audit"
                checked([*build, "--native-telemetry", "-o", audit], name + "-audit-build", **settings)
                assert sha(native) == sha(out / f"{audit.name}-native/native.c")
                work = out / f"{name}-work.json"
                checked([audit, "--work-profile", work], name + "-work")
                audits[name] = json.loads(work.read_text())
            if not (fill or fusion):
                assert native.read_text().count(MARKER) == (enabled == "on")
            offline[name] = built["wall_ms"]
            commands[name] = [app]

    oracle, jit = None, {}
    expected = b"".join(f"{i} {i + 1}\n".encode("ascii") for i in range(1, 100001))
    for name, command in {"vm": [vm, PERF], **commands}.items():
        printed = out / f"{name}.print"
        settings = {} if name == "julia" else {"BENDER_JIT_REPORT": "1"}
        row = checked(command, f"{name}-check", BENDER_MICRO_CHECK_FILE=str(printed), **settings)
        read_rows(row["stdout"], "julia" if name == "julia" else "bender")
        if name == "julia":
            continue
        jit[name] = [line for line in row["stderr"].splitlines() if line.startswith("auto-jit:")]
        assert jit[name]
        values = dict(line.split(",")[1:] for line in row["stdout"].splitlines()
                      if line.startswith("check,"))
        assert set(values) == set(NAMES) and printed.read_bytes() == expected
        if name == "vm":
            oracle = values
        assert values == oracle

    rows = []
    arms = list(commands)
    for block in range(blocks):
        order = arms[block % len(arms):] + arms[:block % len(arms)]
        if block // len(arms) % 2:
            order.reverse()
        result = {}
        for name in order:
            row = checked(commands[name], f"block-{block}-{name}")
            result[name] = {"rows_ms": read_rows(row["stdout"], "julia" if name == "julia" else "bender"),
                            "process_ms": row["wall_ms"]}
        rows.append({"order": order, "samples": result})
    medians = {name: {key: median(row["samples"][name]["rows_ms"][key] for row in rows)
                      for key in NAMES} for name in arms}
    result = {"authorship": "AI-authored Julia transfer screen; vendored port comparison",
              "platform": platform.platform(), "controls": CONTROLS,
              "julia_version": checked([*JULIA, "--version"], "julia-version")["stdout"].strip(),
              "bender_sha256": sha(vm),
              "source_sha256": {"bender": sha(PERF), "julia": sha(julia_source)},
              "openblas": {"path": str(lib), "sha256": sha(lib), "julia_config": config,
                           "threads": int(threads)},
              "contracts": {"matrix_multiply": "same OpenBLAS library, distinct RNG and return values",
                            "matrix_statistics": "Bender uses ordered scalar loops; Julia uses BLAS and returns two statistics"},
              "offline_build_ms": offline, "medians_ms": medians, "blocks": rows, "jit_audit": jit,
               "bender_checks": oracle, "print_sha256": sha(out / "vm.print")}
    if fill or fusion:
        result.update(experiment=experiment, native_work=audits,
                      binaries_sha256={name: sha(cmd[0]) for name, cmd in commands.items() if name != "julia"})
    (out / "receipt.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(medians, indent=2))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("--blocks", type=int, default=5)
    p.add_argument("--experiment", choices=("array-affine", "fill-primitives", "format-fusion"),
                   default="array-affine")
    args = p.parse_args()
    if args.blocks < 1:
        p.error("at least one block is required")
    run(args.out.resolve(), args.blocks, args.experiment)
