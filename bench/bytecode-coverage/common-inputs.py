#!/usr/bin/env python3
"""Run untimed, deterministic input variants of three upstream micro workloads.

python3 -B bench/bytecode-coverage/common-inputs.py --out NEW_DIRECTORY
The original stock drivers and their evidence are read-only. AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
from decimal import Decimal, localcontext
import math
from pathlib import Path
import random
import re
import subprocess

from standard import entry, environment
from standard_capture import ROOT, VM, artifact, bytecode, native, per_function, run, sbcl_build, write
from micro_fib_policy import SOURCES


HERE = Path(__file__).resolve().parent
UP = ROOT / "bench/micro/upstream"
SAMPLES = [(71, 3, 3), (193, 5, 8), (2027, 9, 11)]  # (seed, trials, product dimension)
ROWS = {
    "parse_integers": {"bender": ["round-trip"], "sbcl": ["round-trip", "write-to-string", "parse-integer"],
        "adaptation": "Use fixture uint32s instead of the two stock RNGs. Use each port's stock base-16 "
        "formatter and parser and demand every text/parsed pair rather than Bender's last value or SBCL's sum. "
        "Keep and validate the stock lowercase/uppercase difference."},
    "matrix_statistics": {"bender": ["statistics", "trial-traces"],
        "sbcl": ["randmatstat", "trace4", "gram!", "matmul!", "mean", "sample-std"],
        "adaptation": "Use identical CPU f64 5x5 blocks in trial-major A,B,C,D order. Bender runs the stock "
        "P/Q construction, Gram fourth power and trace expressions eagerly per trial, then its stock two "
        "std/mean ratios. No map-eval RNG graph/batching. SBCL's stock matrix loops and statistic are "
        "unchanged; replace its four fills with fixture blocks and expose both trace vectors as well as ratios.",
        "reduction": "Row-major P=[A B C D], Q=[A B; C D]. Products accumulate k ascending from zero; "
        "fourth power by two squarings, diagonal in index order. Bender may exploit symmetry; SBCL loops "
        "over the full matrix. Means and centered squared deviations reduce in trial order at these sizes, "
        "sample divisor trials-1. Independent oracle uses integer Gram-square entries and their squared sum."},
    "matrix_multiply": {"bender": ["product"], "sbcl": ["matmul!"],
        "adaptation": "Explicit identical row-major f64 tensors/vectors. Call stock Bender linalg/matmul and "
        "the unchanged SBCL matmul! and demand the entire row-major product rather than just C[0,0] or "
        "1,000 indexed entries. No random generation.",
        "reduction": "Each cell is a sum in ascending k. SBCL loops i,k,j; Bender's CPU f64 tiles preserve "
        "the k order of each cell. Integers scaled by 1/8 make every product and accumulation exact here."}}
RATIO_TOL = 2e-15


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Stock source anchor changed: {old!r}")
    return text.replace(old, new)


def section(text, start, stop):
    first = text.index(start)
    return text[first:text.index(stop, first)]


def sources(out):
    inputs = {}
    for lang in ("bender", "sbcl"):
        rel, pin = SOURCES[lang]
        path = UP / rel
        inputs[lang] = artifact(path)
        if not inputs[lang] or inputs[lang]["sha256"] != pin:
            raise ValueError(f"{lang}: missing or changed reviewed source at {path}")
    ben = Path(inputs["bender"]["path"]).read_text()
    sb = Path(inputs["sbcl"]["path"]).read_text()
    driver = (HERE / "common-inputs-kernel.ben").read_text()
    driver = once(driver, "# @STOCK-HEX", section(ben, '    (def s (string/format "%x"', "    (assert").rstrip())
    trace = section(ben, "        (def P (linalg/hcat", "\n      t))")
    assert trace.endswith("])")
    driver = once(driver, "# @STOCK-TRACE", trace[:-1])
    ratios = section(ben, "  [(/ (linalg/std v)", "\n\n").rstrip()
    assert ratios.endswith("])")
    driver = once(driver, "# @STOCK-RATIOS", ratios[:-1])
    bend = out / "common.ben"
    bend.write_text(driver)
    # Reuse the reviewed SBCL types, allocator and matrix functions. Remove
    # unreachable RNG utilities; only input selection and exposed results change.
    matrix = section(sb, "(deftype dvec", "(defun fill-rand!") + section(sb, "(defun matmul!", "(defun matstat-report")
    matrix = once(matrix, "(defun randmatstat (iters)", "(defun randmatstat (iters blocks)")
    matrix = once(matrix, "(w (make-dvec iters))\n        (state " +
                  "(make-array 2 :element-type 'double-float :initial-element 0.0d0)))", "(w (make-dvec iters)))")
    matrix = once(matrix, "(type dvec v w)\n             (type (simple-array double-float (2)) state)",
                  "(type dvec v w)")
    for i, name in enumerate("abcd"):
        matrix = once(matrix, f"({name} (fill-randn! (make-dvec 25) state))",
                      f"({name} (aref blocks (+ (* it 4) {i})))")
    matrix = once(matrix, "(/ (sample-std w) (mean w)))))", "(/ (sample-std w) (mean w)) v w)))")
    driver = (HERE / "common-inputs-kernel.lisp").read_text()
    driver = once(driver, ";; @STOCK-MATRIX", matrix)
    driver = once(driver, ";; @STOCK-HEX", section(sb, "             (s (write-to-string n", "        (unless").rstrip())
    lisp = out / "common.lisp"
    lisp.write_text(driver)
    return bend, lisp, inputs


def product(a, b):
    return [[sum(x * y for x, y in zip(row, col)) for col in zip(*b)] for row in a]


def trace_fourth(matrix):
    gram = product(list(zip(*matrix)), matrix)
    # The Gram square is symmetric, so its squared Frobenius norm is tr(G^4).
    square = product(gram, gram)
    numerator = sum(x*x for row in square for x in row)
    assert numerator < 2**53
    return numerator / 8**8


def ratio(values):
    with localcontext() as ctx:
        ctx.prec = 65
        v = list(map(Decimal.from_float, values))
        mean = sum(v) / len(v)
        return float((sum((x-mean)**2 for x in v) / (len(v)-1)).sqrt() / mean)


def fixture(dest, seed, trials, n):
    dest.mkdir()
    rng = random.Random(seed)
    integers = [0, 1, 15, 16, 255, 256, 2**31-1, 2**31, 2**32-1, 0xA0BCD0EF]
    integers += [rng.getrandbits(32) for _ in range(18)]
    def gen(size):
        return [[rng.randrange(-6, 7) for _ in range(size)] for _ in range(size)]
    matrices = [gen(5) for _ in range(4 * trials)]
    a, b = gen(n), gen(n)
    data = {"dimension": [n], "hex": integers, "blocks": [x for mat in matrices for row in mat for x in row],
            "left": [x for row in a for x in row], "right": [x for row in b for x in row]}
    files = {}
    for name, xs in data.items():
        p = dest / (name + ".txt")
        p.write_text("".join(f"{x}\n" for x in xs))
        files[name] = artifact(p)
    traces = []
    for i in range(trials):
        w, x, y, z = matrices[i*4:i*4+4]
        p = [rw + rx + ry + rz for rw, rx, ry, rz in zip(w, x, y, z)]
        q = [rw + rx for rw, rx in zip(w, x)] + [ry + rz for ry, rz in zip(y, z)]
        traces.append([trace_fourth(p), trace_fourth(q)])
    expected = {"uint32": integers, "traces": traces, "ratios": list(map(ratio, zip(*traces))),
                "product": [x / 64 for row in product(a, b) for x in row]}
    return {"seed": seed, "trials": trials, "dimension": n, "files": files, "oracle": expected}


def check_output(path, oracle, sbcl):
    actual = {"hex": [], "trace": [], "ratios": [], "product": []}
    for line in path.read_text().splitlines():
        tag, *vals = line.split()
        if tag == "hex":
            text, number = vals
            actual[tag].append([text, int(number)])
        else:
            numbers = [float(v.replace("d", "e").replace("D", "e")) for v in vals]
            if not all(map(math.isfinite, numbers)) or len(numbers) != (1 if tag == "product" else 2):
                raise ValueError(f"Unexpected {tag} record")
            actual[tag].append(numbers[0] if tag == "product" else numbers)
    expected_hex = [[format(n, "X" if sbcl else "x"), n] for n in oracle["uint32"]]
    ratios_ok = len(actual["ratios"]) == 1 and all(
        math.isclose(a, b, rel_tol=RATIO_TOL, abs_tol=RATIO_TOL)
        for a, b in zip(actual["ratios"][0], oracle["ratios"]))
    checks = {"parse_integers": actual["hex"] == expected_hex,
              "matrix_statistics": actual["trace"] == oracle["traces"] and ratios_ok,
              "matrix_multiply": actual["product"] == oracle["product"]}
    return actual, checks


def compare_to_vm(actual, baseline):
    def pairs(record):
        return [(text.lower(), n) for text, n in record["hex"]]
    got = actual["ratios"]
    ref = baseline["ratios"]
    same_shape = len(got) == len(ref) == 1 and len(got[0]) == len(ref[0]) == 2
    errors = [abs(x-y) for x, y in zip(got[0], ref[0])] if same_shape else None
    return {"uint32_and_casefolded_hex_equal": pairs(actual) == pairs(baseline),
            "all_trace_pairs_equal": actual["trace"] == baseline["trace"],
            "all_product_cells_equal": actual["product"] == baseline["product"],
            "ratios_exact": same_shape and got == ref, "ratios_abs_errors": errors,
            "ratios_within_tolerance": same_shape and all(math.isclose(x, y, rel_tol=RATIO_TOL, abs_tol=RATIO_TOL)
                                                          for x, y in zip(got[0], ref[0]))}


def library_listing(dest, env, exe):
    # The linalg CPU routines are supplied by libbender.a, not generated from
    # the small wrappers. Bind symbol numbers to the repo's generated registry.
    registry = ROOT / "src/core/linalg_native_gen.c"
    selected = {"la-k44", "la-k14", "la-k11", "la-sum-seq64", "la-gemm-block64", "la-gemm-rows"}
    matched = {sym: name for sym, name in re.findall(r"&((?:lanx_)\d+)_code, /\* (\S+) \*/", registry.read_text())
               if name in selected}
    logical = {**matched, **{s:s for s in ("bender_core_scannumber", "bender_scan_number_base", "cfun_string_format")}}
    symbols = re.findall(r"^\w+\s+[tT]\s+(\S+)$", (dest / "symbols.out").read_text(), re.M)
    enrolled = {s: logical[s.lstrip("_")] for s in symbols if s.lstrip("_") in logical}
    if not enrolled:
        return {"ok": False, "reason": "No linked library symbols found"}
    cmd = run(dest, "library-linked", ["objdump", "-d", "--disassemble-symbols=" + ",".join(enrolled), exe], dest, env)
    text = (dest / "library-linked.out").read_text()
    listed = set(re.findall(r"^[0-9a-fA-F]+ <([^>]+)>:\n\s*[0-9a-fA-F]+:", text, re.M))
    return {"listing": cmd["stdout"], "symbols": enrolled, "registry": artifact(registry),
            "scope": "Linked routines, not a runtime path counter", "ok": cmd["exit"] == 0
            and set(enrolled) <= listed and set(matched.values()) == selected and len(enrolled) == len(logical)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    out = parser.parse_args().out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = environment(out)
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = run(out, "vm-version", [VM, "-v"], ROOT, env)
    vm_version = (out / "vm-version.out").read_text().strip()
    commit = re.search(r"-([0-9a-f]{7,40})$", vm_version)
    if version["exit"] != 0 or not commit:
        raise ValueError("Cannot identify existing VM revision")
    vm_rev = subprocess.check_output(["git", "rev-parse", commit[1]], cwd=ROOT, text=True).strip()
    # Benchmark reports and Make targets can advance while a shared VM is in use.
    # Verify the compiler, runtime, libraries and two stock source trees against it.
    paths = ["src", "lib", "tools", "bench/micro/upstream/bender", "bench/micro/upstream/sbcl",
             ":(exclude)tools/wpo/targets.mk"]
    diff = run(out, "runtime-source-diff", ["git", "diff", "--exit-code", vm_rev, "--", *paths], ROOT, env)
    if diff["exit"] != 0:
        raise ValueError("Existing VM revision differs in runtime, compiler tools, libraries or stock source")
    for tool in ("sbcl", "cc", "objdump"):
        run(out, tool + "-version", [tool, "--version"], out, env)
    bend, lisp, inputs = sources(out)
    byte = bytecode(bend, out, env)
    meta = {"suite": "common-inputs", "revision": head, "runtime_revision": vm_rev, "vm_version": vm_version,
            "authorship": "AI-authored by OpenAI GPT-6.2 Astra",
            "scope": "Deterministic common-input variants; no stock timing or equality-of-instructions claim.",
            "stock_sources": inputs, "driver_sources": [artifact(bend), artifact(lisp)], "vm": artifact(VM),
            "runtime_library": artifact(ROOT / "build/libbender.a"), "bytecode": byte, "rows": ROWS,
            "inputs": {}, "modes": {}, "ratio_rel_tol": RATIO_TOL, "ratio_abs_tol": RATIO_TOL}
    for seed, trials, n in SAMPLES:
        key = f"seed-{seed}"
        meta["inputs"][key] = fixture(out / key, seed, trials, n)
    issues = []
    bsyms = ["main", *(sym for row in ROWS.values() for sym in row["bender"])]
    if not byte["ok"] or not set(bsyms) <= set(byte["definitions"]):
        issues.append("Bender bytecode evidence incomplete")
    for name in ("vm", "c", "direct", "sbcl"):
        dest = out / name
        dest.mkdir()
        arm = meta["modes"][name] = {"samples": {}}
        exe = dest / "app"
        if name == "sbcl":
            syms = ["main", *dict.fromkeys(s for row in ROWS.values() for s in row["sbcl"])]
            code = sbcl_build(lisp, dest, env, syms, entry("nsieve", "sbcl")["build"][0])
            arm["code"] = code
            if not code["disassembly_ok"]:
                issues.append(name + ": incomplete disassembly")
        elif name != "vm":
            code = native(bend, dest, env, name)
            arm["code"] = code
            if code.get("linked_ok") and code.get("direct_evidence_ok"):
                arm["functions"] = per_function(code, bsyms)
                arm["library"] = library_listing(dest, env, exe)
                if not arm["library"]["ok"]:
                    issues.append(name + ": library disassembly incomplete")
            else:
                issues.append(name + ": missing linked evidence")
        if name != "vm" and not arm["code"].get("executable"):
            issues.append(name + ": missing executable")
            continue
        cmd = [VM, "--no-jit", bend] if name == "vm" else [exe]
        for key, spec in meta["inputs"].items():
            receipt = run(dest, key, cmd, out / key, env)
            cell = arm["samples"][key] = {"run": str(dest / (key + ".json")), "exit": receipt["exit"],
                                          "stdout": receipt["stdout"]}
            if receipt["exit"] != 0:
                issues.append(f"{name}/{key}: exit {receipt['exit']}")
                continue
            try:
                actual, checks = check_output(dest / (key + ".out"), spec["oracle"], name == "sbcl")
                cell.update(actual=actual, checks=checks)
                issues.extend(f"{name}/{key}/{row}: mismatch" for row, ok in checks.items() if not ok)
            except (ValueError, KeyError) as exc:
                issues.append(f"{name}/{key}: {exc}")
    for name, arm in meta["modes"].items():
        for key, cell in arm["samples"].items():
            baseline = meta["modes"]["vm"]["samples"].get(key, {}).get("actual")
            if name != "vm" and baseline and "actual" in cell:
                scalars = compare_to_vm(cell["actual"], baseline)
                cell["parity_with_vm"] = scalars
                if not all(scalars[k] for k in ("uint32_and_casefolded_hex_equal", "all_trace_pairs_equal",
                                                 "all_product_cells_equal", "ratios_within_tolerance")):
                    issues.append(f"{name}/{key}: cross-runtime parity failed")
    meta["issues"] = issues
    write(out / "results.json", meta)
    print("common inputs:", "PASS" if not issues else issues)
    return int(bool(issues))


if __name__ == "__main__":
    raise SystemExit(main())
