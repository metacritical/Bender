"""Exercise the real microbenchmark functions once and keep their return values.

AI-authored by OpenAI GPT-6.2 Astra. Only the time loop, observation, and smoke
sizes change; the SBCL file sink is redirected to capture its actual bytes.
"""
import math
from pathlib import Path

from standard_capture import ROOT, artifact, bytecode, digest, launch, native, per_function, sbcl_build, write
from micro_matrix_io_policy import print_row


UP = ROOT / "bench/micro/upstream"
CASES = {
    "recursion_fibonacci": ("fib", (20,), ("fib",)),
    "parse_integers": ("parseintperf", (1000,), ("parseintperf",)),
    "userfunc_mandelbrot": ("mandelperf", (), ("mandelperf", "mandel")),
    "recursion_quicksort": ("sortperf", (5000,), ("sortperf", "qsort!")),
    "iteration_pi_sum": ("pisum", (), ("pisum",)),
    "matrix_statistics": ("randmatstat", (16,), ("randmatstat", "gram!", "matmul!")),
    "matrix_multiply": ("randmatmul", (32,), ("randmatmul", "matmul!")),
    "print_to_file": ("printfd", (1024,), ("printfd",))}
NORMALIZED = "common_quicksort"
# Identical finite values with duplicates, negatives, presorted and reverse runs.
QUICKSORT_INPUT = [((i * 67 + 13) % 103) - 51 for i in range(125)] + list(range(8, -9, -1))
NOTE = {
    "recursion_fibonacci": "Same argument and source recurrence; integer result.",
    "parse_integers": "Different uint32 streams, text case and result demand (last value vs sum); "
                      "both kernels assert every round trip; the two return values are incomparable.",
    "userfunc_mandelbrot": "Same 21 by 26 grid, z=c and 80-update limit; exact sum of escape counts.",
    "recursion_quicksort": "Stock RNG streams differ; compare only within Bender. The separate "
                           "common_quicksort probe calls both actual qsort! functions on identical data.",
    "iteration_pi_sum": "500 passes of 10,000 ascending terms; the final stored double is observed.",
    "matrix_statistics": "Same 16 trials of four 5 by 5 normal matrices. Bender uses linalg graphs; "
                         "SBCL uses a different Gaussian RNG and explicit loops. Both ratios observed.",
    "matrix_multiply": "Two 32 by 32 uniform matrices from different RNGs; Bender demands C[0,0], "
                       "SBCL sums 1,000 indexed entries. Value parity across languages does not apply.",
    "print_to_file": "Same 1-based lines and ASCII/LF bytes from captured files; Bender buffers writes "
                     "and SBCL uses FORMAT. Both return the line count."}


def unique_prefix(text, marker):
    if text.count(marker) != 1:
        raise ValueError(f"Stock suite driver anchor changed: {marker}")
    return text.split(marker)[0]


def drivers(dest):
    sb = unique_prefix((UP / "sbcl/perf.lisp").read_text(), '(timeit "recursion_fibonacci"')
    if sb.count('"/dev/null"') != 1:
        raise ValueError("Stock SBCL output-file anchor changed")
    sb = sb.replace('"/dev/null"', '"printed.txt"')
    ben = unique_prefix((UP / "bender/perf.ben").read_text(), "(defn main [&]")
    ben += """
(defn observed [row-name value]
  (def values (if (indexed? value) value [value]))
  (printf "%s\\t%s" row-name (string/join (map |(string/format "%.17g" $) values) " ")))
(defn main [&]\n"""
    sb += """
(defun observed (label values)
  (format t "~A~C~{~S~^ ~}~%" label #\\Tab values))
(defun main ()
  (setf *random-state* (sb-ext:seed-random-state 1776))\n"""
    for name, (fn, args, _) in CASES.items():
        call = "(" + " ".join([fn, *map(str, args)]) + ")"
        ben += f'  (observed "{name}" {call})\n'
        sb += f'  (observed "{name}" (multiple-value-list {call}))\n'
    values = " ".join(map(str, QUICKSORT_INPUT))
    ben += f'  (def a @[{values}])\n  (observed "{NORMALIZED}" (qsort! a 0 (- (length a) 1))))\n'
    ben += "(os/exit (do (main) 0))\n"
    double_values = " ".join(f"{v}d0" for v in QUICKSORT_INPUT)
    sb += f"""  (let ((a (make-array {len(QUICKSORT_INPUT)} :element-type 'double-float
                         :initial-contents '({double_values}))))
    (observed "{NORMALIZED}" (coerce (qsort! a 0 (1- (length a))) 'list))))\n"""
    bend = dest / "smoke.ben"
    lisp = dest / "smoke.lisp"
    bend.write_text(ben)
    lisp.write_text(sb)
    return bend, lisp


def values(mode):
    if mode["status"] != "ran":
        return {}
    text = Path(mode["stdout"]["path"]).read_text()
    results = {}
    for line in text.splitlines():
        name, _, value = line.partition("\t")
        if name not in (*CASES, NORMALIZED):
            continue
        if name in results:
            raise ValueError(f"Duplicate smoke result: {name}")
        numbers = [float(v.replace("d", "e").replace("D", "e")) for v in value.split()]
        if not numbers or not all(map(math.isfinite, numbers)):
            raise ValueError(f"Missing or non-finite smoke result: {name}")
        results[name] = (value, numbers)
    return results


def valid(name, vs, mode):
    if len(vs) != (2 if name == "matrix_statistics" else 1):
        return False
    v = vs[0]
    if name == "recursion_fibonacci":
        return v == 6765
    if name == "userfunc_mandelbrot":
        return v == 14791
    if name == "iteration_pi_sum":
        return abs(v - 1.6448340718480652) <= 1e-12
    if name == "print_to_file":
        return v == CASES[name][1][0]
    if name == "parse_integers":
        return v.is_integer() and 0 <= v <= (2**32 - 1) * (1000 if mode == "sbcl" else 1)
    if name == "recursion_quicksort":
        return 0 <= v < 1
    return all(x >= 0 for x in vs)


def micro(dest, reviews, base_env, build_template, vm_issue):
    if set(reviews) != set(CASES):
        raise ValueError("Discovery and smoke cases disagree")
    src, lisp = drivers(dest)
    env = {**base_env, "BENDER_MICRO_CHECK_FILE": "printed.txt"}
    byte = {"ok": False, "reason": vm_issue} if vm_issue else bytecode(src, dest, env)
    names = ["main", *dict.fromkeys(symbol for _, _, syms in CASES.values() for symbol in syms)]
    runs, results = {}, {}
    for mode in ("vm", "c", "direct", "sbcl"):
        folder = dest / mode
        folder.mkdir()
        if vm_issue and mode != "sbcl":
            runs[mode] = {"status": "blocked", "reason": vm_issue}
            results[mode] = {}
            continue
        build = None
        if mode == "sbcl":
            build = sbcl_build(lisp, folder, env, names, build_template)
        elif mode != "vm":
            build = native(src, folder, env, mode)
        runs[mode] = launch(mode, src, folder, [], folder, env, build)
        results[mode] = values(runs[mode])
    rows = []
    for name, review in reviews.items():
        func, args, symbols = CASES[name]
        row = {"suite": "eight-row", "workload": name, "source": artifact(UP / "bender/perf.ben"),
               "sbcl_source": artifact(UP / "sbcl/perf.lisp"), "smoke_sources": [artifact(src), artifact(lisp)],
               "bytecode": byte, "function": func, "args": args, "stdin": "null", "modes": {},
               "entry_and_hot": {"bender": ["main", func] + (["mandel"] if func == "mandelperf" else
                                ["qsort!"] if func == "sortperf" else []), "sbcl": ["main", *symbols]},
               "source_work_review": review["comparators"]["sbcl"], "work_difference": NOTE[name],
               "scope": "Single untimed invocation using stock kernel definitions; no upstream warmup or timings."}
        for mode, result in runs.items():
            cell = row["modes"][mode] = dict(result)
            if mode in ("c", "direct"):
                cell["row_functions"] = per_function(cell.get("code"), row["entry_and_hot"]["bender"])
            if result["status"] != "ran":
                continue
            if name not in results[mode]:
                cell["status"] = "missing-result"
                continue
            raw, vs = results[mode][name]
            cell.update(values=vs, printed_value=raw, value_sha256=digest(raw.encode("ascii")),
                        value_checks_ok=valid(name, vs, mode))
            vm_result = results["vm"].get(name)
            if vm_result and (mode != "sbcl" or name in ("recursion_fibonacci", "userfunc_mandelbrot",
                                                          "iteration_pi_sum", "print_to_file")):
                cell["values_equal_vm"] = vs == vm_result[1]
                if mode == "sbcl" and name == "iteration_pi_sum":
                    cell["within_1e-12_of_vm"] = abs(vs[0] - vm_result[1][0]) <= 1e-12
            if name == "print_to_file":
                check = print_row(args[0])["baseline"]
                captured = artifact(dest / mode / "printed.txt")
                cell.update(output_file=captured, expected_sha256=check["expected_sha256"],
                            file_oracle_ok=captured is not None and captured["sha256"] == check["expected_sha256"])
            if name == "recursion_quicksort":
                shared = results[mode].get(NORMALIZED)
                cell.update(shared_input=QUICKSORT_INPUT, shared_sort_expected=sorted(QUICKSORT_INPUT),
                            shared_sorted_values=shared[1] if shared else None,
                            shared_input_sort_ok=bool(shared and shared[1] == sorted(QUICKSORT_INPUT)))
            checks = [v for k, v in cell.items() if k.endswith("_ok")]
            if not all(checks) or not cell.get("within_1e-12_of_vm", cell.get("values_equal_vm", True)):
                cell["status"] = "mismatch"
        rows.append(row)
        write(dest / (name + ".json"), row)
        print("eight-row", name, {k: v["status"] for k, v in row["modes"].items()}, flush=True)
    return rows
