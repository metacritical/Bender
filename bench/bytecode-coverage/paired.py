"""Replay five qualified workloads on compiled SBCL and audit their VM witnesses.

python3 -B bench/bytecode-coverage/paired.py QUALIFICATION --out NEW_DIR
The SBCL listing describes the peer workload; it does not map a VM instruction
to a machine instruction. AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess

from dispatch import ROOT, opcodes, parse
from standard_capture import digest, write


# VM kernel allowlists exclude startup, closures without names, and harnesses.
# The SBCL symbols are native listing targets, not a bytecode translation.
PANEL = "fib tak tree count-nodes hash-lookup adder closures symbols qsort! weighted-sum sorting matrix"
SCALAR = "packed-lanes tile-walk difference-energy"
RUNTIME = ("rt-records rt-packet rt-label-bytes rt-packet-score rt-lazy-routes rt-lazy-one "
           "rt-scratch rt-fibers rt-exchange rt-worker rt-relay")
PEERS = {
    "supplemental-runtime": ("bench/bytecode-coverage/supplemental-runtime.ben",
        "bench/bytecode-coverage/supplemental-runtime.lisp",
        RUNTIME + " rt-dispatch-control rt-dispatch-noop rt-pull-head",
        RUNTIME + " rt-read-head rt-dispatch-recurrence rt-drive",
        '(destructuring-bind (mode n seed) (cdr sb-ext:*posix-argv*) '
        '(supplemental-runtime:run-panel mode (parse-integer n) (parse-integer seed)))'),
    "supplemental-scalar": ("bench/bytecode-coverage/supplemental-scalar.ben",
        "bench/bytecode-coverage/supplemental-scalar.lisp", SCALAR, SCALAR, ""),
    "benchmarksgame-k-nucleotide": ("bench/benchmarksgame/k-nucleotide.ben",
        "bench/benchmarksgame/sbcl/k-nucleotide.lisp",
        "update-count count-kmers print-frequencies count-specific extract-three",
        "kn-count-kmers kn-print-frequencies kn-specific-count kn-extract-three", "(game-main)"),
    "spec-lisp-panel-panel": ("bench/spec-lisp-panel/panel.ben", "bench/spec-lisp-panel/panel.lisp",
        PANEL, PANEL, ""),
    "micro-extended-opensimplex-bender-opensimplex": ("bench/micro/extended/opensimplex/bender/opensimplex.ben",
        "bench/micro/extended/opensimplex/sbcl/opensimplex.cl", "seed-perm noise2 contrib pass-total",
        "seed-perm noise2 contrib", "(main)"),
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load(path):
    return json.loads(path.read_bytes())


def panel_values(data):
    names = b"fib tak binary-trees hash-lookup closures symbols sorting matrix".split()
    lines = data.split(b"\n")
    require(len(lines) == len(names) + 1 and not lines[-1], "missing or extra panel rows")
    values = []
    for name, line in zip(names, lines):
        match = re.fullmatch(rb"([a-z-]+),(-?\d+),(-?\d+),(\d+\.\d+)", line)
        require(match and match[1] == name and math.isfinite(float(match[4])), f"invalid panel row: {line!r}")
        values.append(match.groups()[:3])
    return values


def compare(workload, args, vm, peer):
    if workload == "spec-lisp-panel-panel":
        require(panel_values(vm) == panel_values(peer), "panel names or integer checksums differ")
        return {"rule": "eight ordered names and both checksums, excluding only finite nonnegative elapsed ms"}
    if workload == "micro-extended-opensimplex-bender-opensimplex":
        base = ROOT / "bench/micro/extended"
        meta = load(base / "manifest.json")["benchmarks"]["opensimplex"]
        tol = meta["tol"]
        left, right = float(vm), float(peer)
        require(meta["cmp"] == "numeric" and math.isfinite(tol) and tol >= 0 and
                all(map(math.isfinite, (left, right))) and abs(left - right) <= tol, "noise results differ")
        if args == meta["check"]:
            reference = float((base / meta["expected"]["check"]).read_bytes())
            require(max(abs(reference - left), abs(reference - right)) <= tol, "noise differs from official result")
        return {"rule": "finite absolute tolerance", "tolerance": tol, "vm": left, "sbcl": right}
    require(vm and vm == peer, f"{workload}: bytes differ or are empty")
    return {"rule": "exact bytes"}


def replay(sbcl, dest, cwd, peer, symbols, entry, args, stdin):
    # Load one FASL, execute on the actual argv and stdin, then disassemble from
    # that same process. Top-level script peers run on LOAD. Collect listing in
    # a separate stream so no diagnostics or output normalization hide mismatches.
    fasl = dest / "peer.fasl"
    listing = dest / "disassembly.txt"
    wrapper = dest / "run.lisp"
    env = {**os.environ, "LC_ALL": "C", "PAIR_SOURCE": str(peer), "PAIR_FASL": str(fasl),
           "PAIR_LISTING": str(listing)}
    sb = [sbcl, "--noinform", "--no-sysinit", "--no-userinit"]
    compile_form = ('(multiple-value-bind (file warnings failure) '
                    '(compile-file (sb-ext:posix-getenv "PAIR_SOURCE") :output-file (sb-ext:posix-getenv "PAIR_FASL")) '
                    '(declare (ignore warnings)) (assert (and file (not failure))))')
    compile_cmd = [*sb, "--non-interactive", "--eval", compile_form]
    run_cmd = [*sb, "--script", str(wrapper), *args]
    package = "supplemental-runtime" if peer.name == "supplemental-runtime.lisp" else "cl-user"
    wrapper.write_text(f'''(load (sb-ext:posix-getenv "PAIR_FASL") :verbose nil :print nil)
{entry}
(in-package :{package})
(with-open-file (out (sb-ext:posix-getenv "PAIR_LISTING") :direction :output :if-exists :error)
  (let ((*standard-output* out))
    (dolist (name '({symbols}))
      (assert (compiled-function-p (symbol-function name)))
      (format t "FUNCTION ~A~%" name)
      (disassemble name))))
''')
    for label, command, data in (("compile", compile_cmd, b""), ("sbcl", run_cmd, stdin)):
        with (dest / (label + ".out")).open("wb") as out, (dest / (label + ".err")).open("wb") as err:
            subprocess.run(command, cwd=cwd, env=env, input=data, stdout=out, stderr=err, timeout=180, check=True)
    text = listing.read_text()
    blocks = re.split(r"^FUNCTION (\S+)\n", text, flags=re.M)
    require(blocks[1::2] == symbols.upper().split(), "missing disassembled functions")
    for name, block in zip(blocks[1::2], blocks[2::2]):
        require("; disassembly for " in block and
                re.search(r"^;\s*[0-9A-F]+:\s+(?:L\d+:\s+)?[0-9A-F]{2,}\s+\S+", block, re.M | re.I),
                f"no native instructions in disassembly for {name}")
    return run_cmd, (dest / "sbcl.out").read_bytes()


def audit_row(sbcl, path, plan, ops, dest):
    key = plan["id"]
    source_name, peer_name, allowed, symbols, entry = PEERS[key]
    receipt = load(path / "receipt.json")
    command = receipt["command"]
    args = plan.get("args", [])
    source = ROOT / source_name
    peer = ROOT / peer_name
    cwd = Path(receipt["cwd"]).resolve(strict=True)
    expected_cwd = (ROOT / plan["cwd"]).resolve() if "cwd" in plan else path.resolve()
    require(plan == receipt["workload"] and plan["source"] == source_name and
            receipt["status"] == "observed" and receipt["returncode"] == 0, "unqualified workload")
    require(command[1:] == ["--no-jit", str(source), *args] and cwd == expected_cwd,
            f"recorded command/cwd no longer matches {key}; run on the original qualification checkout")
    require(digest(source.read_bytes()) == receipt["source_sha256"], f"stale source: {source}")
    vm = (path / "stdout").read_bytes()
    require(digest(vm) == receipt["stdout_sha256"] and ("expected" not in plan or vm == plan["expected"].encode()),
            "stale VM output")
    raw = (path / "sites.log").read_bytes()
    counts, sites, reports = parse(raw.decode(), command[2], ops)
    require(counts == receipt["counts"] and reports == receipt["vm_reports"] and sites == load(path / "sites.json")
            and all(lost == 0 for _, lost in reports), "inconsistent or dropped site data")
    stdin = plan.get("stdin", "").encode()
    dest.mkdir()
    (dest / "stdin").write_bytes(stdin)
    (dest / "vm.out").write_bytes(vm)
    run_cmd, result = replay(sbcl, dest, cwd, peer, symbols, entry, args, stdin)
    comparison = compare(key, args, vm, result)
    kernels = set(allowed.split())
    named = [s for s in sites if s[0] in kernels]
    require(named, "no allowed named kernels ran")
    write(dest / "named-sites.json", named)
    record = {"workload": key, "plan": plan, "receipt": str(path / "receipt.json"), "vm_command": command,
              "cwd": str(cwd), "stdin_sha256": digest(stdin), "vm_source": source_name,
              "vm_source_sha256": receipt["source_sha256"], "vm_stdout_sha256": digest(vm),
              "raw_sites_sha256": digest(raw), "vm_reports": reports, "sbcl_command": run_cmd,
              "sbcl_source": peer_name, "sbcl_source_sha256": digest(peer.read_bytes()),
              "sbcl_stdout_sha256": digest(result), "comparison": comparison, "disassembly": "disassembly.txt",
              "disassembly_sha256": digest((dest / "disassembly.txt").read_bytes()), "sbcl_functions": symbols.split(),
              "kernel_allowlist": sorted(kernels), "named_mnemonics": sorted({s[3] for s in named})}
    write(dest / "pair.json", record)
    return named


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qualification", type=Path)
    parser.add_argument("--out", type=Path, required=True, help="new evidence directory")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True)
    sbcl = shutil.which("sbcl")
    require(sbcl, "SBCL not found")
    plans = {}
    for group in ("existing", "supplemental"):
        directory = args.qualification.resolve(strict=True) / group
        for row in load(directory / "plan.json"):
            key = row["id"]
            if key in PEERS:
                require(key not in plans, f"duplicate plan row {key}")
                plans[key] = (directory / key, row)
    require(plans.keys() == PEERS.keys(), "missing paired workload")
    ops = opcodes()
    witnesses = {}
    for key in PEERS:
        named = audit_row(sbcl, *plans[key], ops, out / key)
        for name, code_hash, pc, op, hits in named:
            if op not in witnesses or hits > witnesses[op]["dispatches"]:
                witnesses[op] = {"workload": key, "source": PEERS[key][0], "definition": name,
                                 "definition_hash": code_hash, "pc": pc, "dispatches": hits}
        print(f"{key}: verified, {len({s[3] for s in named})} named mnemonics")
    require(set(witnesses) == set(ops), f"missing named opcodes: {set(ops) - witnesses.keys()}")
    write(out / "witnesses.json", dict(sorted(witnesses.items())))
    with (out / "witnesses.tsv").open("w", newline="") as stream:
        table = csv.writer(stream, delimiter="\t", lineterminator="\n")
        table.writerow(["opcode", "mnemonic", "source", "definition", "definition_hash", "pc", "dispatches",
                        "paired_workload", "sbcl_source", "workload_disassembly"])
        for opcode, mnemonic in enumerate(ops):
            site = witnesses[mnemonic]
            key = site["workload"]
            table.writerow([opcode, mnemonic, site["source"], site["definition"], site["definition_hash"],
                            site["pc"], site["dispatches"], key, PEERS[key][1], f"{key}/disassembly.txt"])
    write(out / "summary.json", {"verified_workloads": list(PEERS), "named_mnemonics": len(witnesses),
                                 "dropped_events": 0, "sbcl": subprocess.check_output([sbcl, "--version"], text=True).strip()})
    print(f"{len(witnesses)}/{len(ops)} named mnemonics in five verified pairs; {out}")


if __name__ == "__main__":
    main()
