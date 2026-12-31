#!/usr/bin/env python3
"""Check the eight upstream and eleven extended workloads on this Bender build.

Use a new evidence directory: python3 -B bench/bytecode-coverage/standard.py --out /path/to/standard
AI-authored by OpenAI GPT-6.2 Astra. No VM build, network dependency fetch or timing enrollment.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import sys

from standard_capture import EXT, ROOT, VM, artifact, bytecode, digest, launch, native, per_function, run, sbcl_build, write

sys.path.insert(0, str(ROOT / "bench"))
from panel_scope import MICRO, micro_panel


def import_file(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


verify = import_file("idiomatic_compare", EXT / "idiomatic-compare.py").verify
MANIFEST = json.loads((EXT / "manifest.json").read_bytes())
POLICY = json.loads((EXT / "panel-work-policy.json").read_bytes())
PINS = dict(line.split("  ", 1)[::-1] for line in (EXT / "panel-reviewed-sources.sha256").read_text()
            .splitlines() if line and not line.startswith("#"))
MODES = ("vm", "c", "direct", "sbcl")
ENV = {**MANIFEST["run_policy"]["single_thread_env"], "BENDER_NO_PROFILE": "1", "BENDER_LANES": "0",
       "BENDER_NUM_THREADS": "1", "BENDER_JIT": "off", "BENDER_TOOLS": str(ROOT / "tools"),
       "BENDER_WPO_NOTES": "1", "BENDER_EXEC_DEBUG": "1", "LC_ALL": "C"}
HOT = {"binarytrees": ("item-check", "build-tree loop-depths"),
       "merkletrees": ("cal-hash", "cal-hash check"),
       "nbody": ("advance", "advance applyforces"),
       "spectral-norm": ("Au", "eval-A-times-u eval-At-times-u"),
       "fannkuch-redux": ("count-flips", "fannkuch next-permutation"),
       "nsieve": ("nsieve", "nsieve"), "lru": ("lru-get", "lru-get lru-put"),
       "coro-prime-sieve": ("filter-multiples", "make-filter"),
       "json-serde": ("serialize-into", "parse-value ser"),
       "sha256": ("process-block", "sha256-hex compress"),
       "opensimplex": ("noise2", "noise2 contrib")}


def entry(name, lang):
    rows = [e for e in MANIFEST["entries"] if e["id"] == f"{name}/{lang}"]
    if len(rows) != 1:
        raise ValueError(f"Expected one manifest entry: {name}/{lang}")
    return rows[0]


def source(e):
    return Path(e["srcs"].format(src=EXT / e["src_dir"]))


def check_pins(paths):
    for path in paths:
        if digest(path.read_bytes()) != PINS[str(path.relative_to(EXT))]:
            raise ValueError(f"Reviewed source/input mismatch: {path}")


def environment(row_dir):
    return {**ENV, "XDG_CACHE_HOME": str(row_dir / "cache")}


def extended(name, dest, vm_issue):
    bench = MANIFEST["benchmarks"][name]
    args = bench["check"]
    expected = EXT / bench["expected"]["check"]
    bend, peer = (entry(name, language) for language in ("bender", "sbcl"))
    src, lisp = source(bend), source(peer)
    files = {"json-serde": ["sample.json"], "sha256": ["data.txt"]}.get(name, [])
    inputs = [EXT / name / "data" / file for file in files]
    check_pins([src, lisp, expected, *inputs, EXT / "manifest.json", EXT / "panel-work-policy.json"])
    row = {"suite": "extended", "workload": name, "args": args, "stdin": "null",
           "source": artifact(src), "sbcl_source": artifact(lisp), "inputs": [artifact(p) for p in inputs],
           "expected": artifact(expected), "tolerance": bench.get("tol"),
           "source_work_review": POLICY[name].get("sbcl", POLICY[name].get("default")),
           "modes": {}}
    env = environment(dest)
    row["bytecode"] = {"ok": False, "reason": vm_issue} if vm_issue else bytecode(src, dest, env)
    row["entry_and_hot"] = {"bender": ["main", HOT[name][0]], "sbcl": ["main", *HOT[name][1].split()]}
    modes = (*MODES, "sbcl-serial") if not peer["single_thread"] else MODES
    for mode in modes:
        directory = dest / mode
        directory.mkdir()
        is_peer = mode.startswith("sbcl")
        if vm_issue and not is_peer:
            row["modes"][mode] = {"status": "blocked", "reason": vm_issue}
            continue
        template = peer if is_peer else bend
        cwd = Path(template["cwd"].format(out=directory, ext=EXT))
        build = None
        if is_peer:
            build = sbcl_build(lisp, directory, env, row["entry_and_hot"]["sbcl"],
                               peer["build"][0], serial=mode == "sbcl-serial")
            if mode == "sbcl-serial":
                row["serial_source_work_review"] = POLICY[name]["sbcl-upstream-serial-branch"]
            if name == "spectral-norm" and mode == "sbcl" and build["build_exit"] == 0:
                # Follow the stock harness's check before entering a potentially nonadvancing loop.
                count = run(directory, "thread-count", ["sbcl", "--noinform", "--no-sysinit", "--no-userinit",
                            "--disable-debugger", "--non-interactive", "--load", lisp, "--eval",
                            '(princ (if (member :sb-thread *features*) (get-thread-count) "serial"))'],
                            directory, env)
                value = (directory / "thread-count.out").read_text().strip()
                if count["exit"] != 0 or (value != "serial" and not (value.isdecimal() and
                                                                      1 <= int(value) <= int(args[0]))):
                    row["modes"][mode] = {"status": "blocked", "code": build,
                            "reason": f"Host thread count {value!r} invalid for N={args[0]}; see thread-count.json"}
                    continue
        elif mode != "vm":
            build = native(src, directory, env, mode)
        result = launch(mode, src, directory, args, cwd, env, build)
        if mode in ("c", "direct"):
            result["row_functions"] = per_function(build, row["entry_and_hot"]["bender"])
        comparator = template.get("check_override") or bench["cmp"]
        result["comparator"] = comparator
        if result["status"] == "ran":
            out = (directory / "run.out").read_bytes()
            result["oracle_ok"] = verify(out, expected.read_bytes(), comparator, bench.get("tol", 0))
            if comparator == "numeric":
                result["values"] = [float(v) for v in out.split()]
            if not result["oracle_ok"]:
                result["status"] = "mismatch"
        row["modes"][mode] = result
    reference = row["modes"]["vm"].get("stdout")
    for result in row["modes"].values():
        if reference and result.get("status") in ("ran", "mismatch"):
            result["stdout_sha256_equals_vm"] = result["stdout"]["sha256"] == reference["sha256"]
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--suite", choices=["all", "extended", "eight-row"], default="all")
    opts = parser.parse_args()
    out = opts.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = run(out, "vm-version", [VM, "-v"], ROOT, ENV)
    vm_issue = None
    if version["exit"] != 0 or head[:9] not in (out / "vm-version.out").read_text():
        vm_issue = "Missing build/bender or VM version does not match this revision"
    meta = {"revision": head, "vm": artifact(VM), "runtime": artifact(ROOT / "build/libbender.a"),
            "vm_version": (out / "vm-version.out").read_text().strip(),
            "vm_issue": vm_issue, "environment": ENV,
            "authorship": "AI-authored by OpenAI GPT-6.2 Astra", "rows": []}
    for tool, args in (("sbcl", ["--version"]), ("cc", ["--version"]), ("objdump", ["--version"])):
        run(out, tool + "-version", [tool, *args], ROOT, ENV)
    if opts.suite in ("eight-row", "all"):
        from standard_micro import micro
        dest = out / "eight-row"
        dest.mkdir()
        try:
            meta["rows"].extend(micro(dest, micro_panel(ROOT)["rows"], environment(dest),
                                      entry("nsieve", "sbcl")["build"][0], vm_issue))
        except (OSError, ValueError, KeyError) as exc:
            meta["rows"].extend({"suite": "eight-row", "workload": name, "status": "blocked",
                                 "reason": str(exc)} for name in MICRO)
    if opts.suite in ("extended", "all"):
        for name in MANIFEST["benchmarks"]:
            dest = out / "extended" / name
            dest.mkdir(parents=True)
            try:
                row = extended(name, dest, vm_issue)
            except (OSError, ValueError, KeyError) as exc:
                row = {"suite": "extended", "workload": name, "status": "blocked", "reason": str(exc)}
            write(dest / "row.json", row)
            meta["rows"].append(row)
            print("extended", name, {k: v["status"] for k, v in row.get("modes", {}).items()}, flush=True)
    issues = audit(meta)
    meta["issues"] = issues
    write(out / ("results.json" if opts.suite == "all" else opts.suite + ".json"), meta)
    return int(bool(issues))


def audit(meta):
    issues = []
    for row in meta["rows"]:
        name = row["workload"]
        if row.get("status") == "blocked" or row.get("bytecode", {}).get("ok") is False:
            issues.append(f"{name}: source or bytecode unavailable")
        for mode, cell in row.get("modes", {}).items():
            code = cell.get("code") or {}
            if cell["status"] not in ("ran", "blocked"):
                issues.append(f"{name}/{mode}: {cell['status']}")
            for key in ("linked_ok", "direct_evidence_ok", "disassembly_ok"):
                if code.get(key) is False:
                    issues.append(f"{name}/{mode}: {key} failed")
    return issues


if __name__ == "__main__":
    sys.exit(main())
