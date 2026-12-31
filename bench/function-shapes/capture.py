"""Capture comparable function bodies, not timings. AI-authored by OpenAI GPT-6.2 Astra."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import subprocess

from compare import comparison

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BENCH = ROOT / "bench"
GAME = BENCH / "benchmarksgame"
MICRO = BENCH / "micro/upstream"
BENDER = ROOT / "build/bender"
GAMES = ("binary-trees", "fannkuch", "fasta", "k-nucleotide", "mandelbrot",
         "nbody", "regex-redux", "revcomp", "spectralnorm")
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "WPO_", "JANET_"))}
ENV.update(CC="clang", BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"), BENDER_NO_PROFILE="1")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(dst, label, args, **flags):
    proc = subprocess.run(list(map(str, args)), cwd=dst, env={**ENV, **flags}, capture_output=True, timeout=300)
    (dst / (label + ".log")).write_bytes(proc.stdout)
    (dst / (label + ".err")).write_bytes(proc.stderr)
    with (dst / "commands.jsonl").open("a") as f:
        print(json.dumps(dict(label=label, argv=list(map(str, args)), flags=flags, rc=proc.returncode)), file=f)
    if proc.returncode:
        raise RuntimeError(f"{dst}/{label}: {proc.stderr[-1500:]!r}")
    return proc.stdout.decode()


def text_symbols(dst, exe, tag):
    text = run(dst, tag + "-symbols", ["nm", "-n", "-U", exe])
    return [s for s in re.findall(r"^[0-9a-fA-F]+ [tT] _(.+)$", text, re.M)
            if s != "_mh_execute_header"]


def disassemble(dst, exe, tag, syms):
    if not syms:
        raise ValueError(f"{exe}: no symbols selected")
    flag = "--disassemble-symbols=" + ",".join("_" + s for s in syms)
    asm = run(dst, tag, ["/usr/bin/objdump", "-d", "--no-show-raw-insn", flag, exe])
    missing = [s for s in syms if f"<_{s}>:" not in asm]
    if missing:
        raise ValueError(f"{exe}: missing disassembly of {missing}")


def lisp(dst, label, source, pre=(), argv=(), closure=False):
    text = source.read_text()
    names = re.findall(r"^\(defun\s+([^\s()]+)", text, re.M | re.I)
    fasl = dst / (label + ".fasl")
    sbcl = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit", "--non-interactive"]
    run(dst, label + "-compile", [*sbcl, *pre, "--eval",
        f"(multiple-value-bind (o w failure) (compile-file {json.dumps(str(source))} "
        f":output-file {json.dumps(str(fasl))}) (declare (ignore o w)) (when failure (error \"compile failed\")))"])
    args_form = " ".join(json.dumps(a) for a in ["inspection", *argv])
    names_form = " ".join(names)
    listing = run(dst, label, [*sbcl, "--eval", f"(setf sb-ext:*posix-argv* '({args_form}))", "--load", fasl,
        "--eval", f"(dolist (name '({names_form})) (disassemble (symbol-function name)))",
        *(["--eval", "(disassemble (adder 3))"] if closure else [])])
    if listing.count("; disassembly for ") < len(names) + int(closure):
        raise ValueError(f"{label}: missing SBCL function")
    return dict(source=source.name, source_sha256=digest(source), fasl=digest(fasl), functions=names)


def bender(dst, source, panel):
    flags = {"BENDER_NATIVE_RECURSIVE_FP_COUNT": "1"} if panel else {}
    exe = dst / "image"
    run(dst, "compile", [BENDER, "build", source, "--production", "--no-jit", "--no-pgo",
                         "--no-incremental", "-o", exe], **flags)
    run(dst, "graph", [BENDER, HERE / "bytecode.ben", source, dst / "bytecode.tsv"], **flags)
    defs = {}
    for row in (dst / "bytecode.tsv").read_text().splitlines():
        fid, name, pc, word, _, ins, _ = row.split("\t", 6)
        entry = defs.setdefault(int(fid), dict(name=name, words=[], opcodes=[]))
        if int(pc) != len(entry["words"]):
            raise ValueError(f"{name}: nonconsecutive bytecode")
        entry["words"].append(int(word))
        entry["opcodes"].append(ins.strip("()[]").split()[0])
    code = (dst / "image-native/native.c").read_text()
    kernels = (dst / "image-native/native-names.txt").read_text().splitlines()
    all_symbols = text_symbols(dst, exe, "bender")
    # Only select names actually used as functions in the generated translation unit.
    exported = {*kernels, *(name + "_wrapper" for name in kernels)}
    generated = [s for s in all_symbols if (s in exported or re.match(r"^(?:nx|nr\d|nf_|k_|native_init$|kwrap|native_k)", s))
                 and re.search(r"\b" + re.escape(s) + r"\s*\(", code)]
    disassemble(dst, exe, "bender-asm", generated)
    for fid, entry in defs.items():
        words = entry.pop("words")
        entry["pcs"] = len(words)
        desc = re.search(rf"static const uint32_t (?:nx_{fid}|nr{fid})_words\[\] = \{{([^}}]+)\}};", code)
        entry["descriptor_words_checked"] = bool(desc)
        if desc and list(map(int, desc[1].split(","))) != words:
            raise ValueError(f"{source.name}:{entry['name']}: analyzer and emitted descriptor disagree")
        name = entry["name"]
        entry["linked"] = [s for s in generated
                           if re.search(rf"(?:\bnr|(?:^|_)nx_|^nf_|^nxpr_(?:fold|tree)_|^nx_hb_|^nx_wpo_unboxed_){fid}(?:_|$)", s)
                           or (name in kernels and s in (name, name + "_wrapper"))]
    return dict(source=str(source.relative_to(ROOT)), source_sha256=digest(source), executable=digest(exe),
                generated_c=digest(dst / "image-native/native.c"), symbols=generated, definitions=defs)


def capture(args):
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise ValueError("This diagnostic compares Apple ARM64 Mach-O images with native SBCL.")
    out = args.out.resolve()
    out.mkdir(parents=True)
    report = dict(revision=run(out, "git", ["git", "-C", ROOT, "rev-parse", "HEAD"]).strip(),
                  bender=run(out, "version", [BENDER, "-v"]).strip(),
                  cc=run(out, "clang", ["clang", "--version"]).splitlines()[0],
                  sbcl=run(out, "sbcl", ["sbcl", "--version"]).strip(), cases={})
    for name in [*GAMES, "panel", "loops", "micro"]:
        dst = out / name
        dst.mkdir()
        peers = {}
        if name in GAMES:
            source = GAME / (name + ".ben")
            csrc = GAME / "ports/c" / (name + ".c")
            ccflags = ["-O2", "-fno-fast-math", "-ffp-contract=off", "-std=c11"]
            for policy in ("sbcl", "sbcl-best"):
                peers[policy] = lisp(dst, policy, GAME / policy / (name + ".lisp"))
        elif name == "panel":
            base = BENCH / "spec-lisp-panel"
            source, csrc = base / "panel.ben", None
            for policy in ("default", "declared"):
                pre = ["--eval", "(push :panel-declared *features*)"] if policy == "declared" else []
                peers[policy] = lisp(dst, policy, base / "panel.lisp", pre, ["8", "1"] * 8, True)
        elif name == "loops":
            base = BENCH / "aot-loops"
            source, csrc = base / "loops.ben", base / "loops.c"
            ccflags = ["-O3", "-ffp-contract=off", "-std=c11"]
            peers["declared"] = lisp(dst, "declared", base / "loops.lisp", argv=["64", "1"])
        else:
            source, csrc = MICRO / "bender/perf.ben", MICRO / "c/perf.c"
            ccflags = ["-O2", "-std=c99", "-I" + str(args.dsfmt.resolve()),
                       "-I" + str(args.openblas / "include"), "-L" + str(args.openblas / "lib"),
                       "-lopenblas", "-lm", "-lpthread"]
            # Compile all original definitions; omit only the top-level timing invocations.
            text, marker, _ = (MICRO / "sbcl/perf.lisp").read_text().partition('(timeit "recursion_fibonacci"')
            if not marker:
                raise ValueError("micro SBCL harness changed")
            definitions = dst / "definitions.lisp"
            definitions.write_text(text)
            peers["sbcl"] = lisp(dst, "sbcl", definitions)
        case = dict(bender=bender(dst, source, name == "panel"), sbcl=peers)
        if csrc:
            exe = dst / "c-peer"
            run(dst, "c-build", ["clang", csrc, *ccflags, "-o", exe])
            symbols = text_symbols(dst, exe, "c")
            disassemble(dst, exe, "c-asm", symbols)
            case["c"] = dict(source=str(csrc.relative_to(ROOT)), source_sha256=digest(csrc),
                             executable=digest(exe), symbols=symbols)
        report["cases"][name] = case
        print(name, len(case["bender"]["definitions"]), "definitions", flush=True)
    (out / "index.json").write_text(json.dumps(report, indent=2) + "\n")
    comparison(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--dsfmt", required=True, type=Path, help="micro panel's pinned dSFMT 2.2.4 source directory")
    parser.add_argument("--openblas", type=Path, default=Path("/opt/homebrew/opt/openblas"))
    capture(parser.parse_args())
