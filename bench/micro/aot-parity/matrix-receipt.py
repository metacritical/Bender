"""AI-authored path-free publication receipt for a completed strict AOT panel."""
import json
from pathlib import Path
import sys


def artifact_name(path):
    for part in ("/tools/", "/src/", "/bench/micro/"):
        if part in path:
            return part.strip("/") + "/" + path.split(part, 1)[-1]
    return Path(path).name


def compact(raw):
    n = len(raw["commands"])
    if raw["mode"] != "full_panel" or n not in (5, 6) or len(raw["blocks"]) % n or len(raw["blocks"]) < n:
        raise ValueError("expected a complete, position-balanced scored panel")
    names = ("kernel_min_of_five_ms", "process_ms", "load_before", "load_after")
    obs = {k: raw[k] for k in ("authorship", "started_utc", "finished_utc", "machine",
                              "baseline", "quantum", "runtime_git", "runtime_modes", "transforms")}
    obs["compiler"] = raw["compiler"]["version"]
    obs["julia"] = raw["julia"]["stdout"].splitlines()
    obs["input_hashes"] = sorted((artifact_name(p), h) for p, h in raw["input_sha256"].items()
                                 if p.endswith(("bender", "bender.h", "libbender.a", "perf.ben", "perf.jl",
                                                "index.patch", "fill.py", "small.c", "small.ben", "small.py",
                                                "normal.py", "normal.c", "normal-prep.ben")))
    obs["builds"] = {arm: {"hashes": sorted((artifact_name(p), h) for p, h in build["sha256"].items()),
                           "offline_steps_ms": {k: build[k]["elapsed_ms"] for k in ("emit", "link")}}
                     for arm, build in raw["builds"].items()}
    checked = ("values", "print_bytes", "print_sha256")
    obs["suite_checks"] = {a: {k: r[k] for k in checked}
                           for a, r in raw["suite_checks"].items()}
    obs["native_work"] = {a: {k: raw["suite_checks"][a]["run"]["native_work"]["deterministic"][k]
                               for k in ("native_entries", "native_ops")}
                          for a in raw["builds"]}
    for name in ("small_module", "normal_module"):
        if name in raw:
            module = raw[name]
            obs[name] = {"hashes": [(artifact_name(p), h) for p, h in module["sha256"].items()],
                         "offline_ms": module["compile_and_link"]["elapsed_ms"]}
    obs["dgemm"] = {k: raw["dgemm"][k] for k in ("identical_bytes", "initial_zero_bytes_checked")}
    obs["dgemm"]["A_B_C_sha256"] = raw["dgemm"]["snapshots"]["vm_reference"]["part_sha256"]
    obs["blocks"] = [{"index": b["index"], "order": b["order"],
                      "samples": {a: {k:s[k] for k in names} for a,s in b["samples"].items()}}
                     for b in raw["blocks"]]
    obs["summary"] = {n: {k: s[k] for k in ("median_ms", "median_paired_ratio")} for n,s in raw["summary"].items()}
    return obs


if __name__ == "__main__":
    src, out = (Path(p) for p in sys.argv[1:])
    with out.open("x") as f:
        json.dump(compact(json.loads(src.read_text())), f, indent=2)
        f.write("\n")
