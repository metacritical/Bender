"""Capture comparable function bodies, not timings. AI-authored by OpenAI GPT-6.2 Astra.

Mach-O and SBCL listing helpers from the function-shapes audit, scoped to the
application benchmarks. Receive the local driver's command recorder explicitly.
"""
import json
import re


def text_symbols(capture, dst, exe, tag):
    text = capture(dst, tag + "-symbols", ["nm", "-n", "-U", exe])
    return [s for s in re.findall(r"^[0-9a-fA-F]+ [tT] _(.+)$", text, re.M)
            if s != "_mh_execute_header"]


def disassemble(capture, dst, exe, tag, syms):
    if not syms:
        raise ValueError(f"{exe}: no symbols selected")
    flag = "--disassemble-symbols=" + ",".join("_" + s for s in syms)
    asm = capture(dst, tag, ["/usr/bin/objdump", "-d", "--no-show-raw-insn", flag, exe])
    missing = [s for s in syms if f"<_{s}>:" not in asm]
    if missing:
        raise ValueError(f"{exe}: missing disassembly of {missing}")


def lisp_listing(capture, dst, label, source, sbcl, pre, argv, closure):
    names = re.findall(r"^\(defun\s+([^\s()]+)", source.read_text(), re.M | re.I)
    fasl = dst / (label + ".fasl")
    capture(dst, label + "-compile", [*sbcl, *pre, "--eval",
            f"(multiple-value-bind (o w failure) (compile-file {json.dumps(str(source))} "
            f":output-file {json.dumps(str(fasl))}) (declare (ignore o w)) (when failure (error \"compile failed\")))"])
    args_form = " ".join(json.dumps(a) for a in ["inspection", *argv])
    names_form = " ".join(names)
    listing = capture(dst, label, [*sbcl, "--eval", f"(setf sb-ext:*posix-argv* '({args_form}))", "--load", fasl,
                      "--eval", f"(dolist (name '({names_form})) (disassemble (symbol-function name)))",
                      *(["--eval", "(disassemble (adder 3))"] if closure else [])])
    if listing.count("; disassembly for ") < len(names) + int(closure):
        raise ValueError(f"{label}: missing SBCL function")
    return names, listing
