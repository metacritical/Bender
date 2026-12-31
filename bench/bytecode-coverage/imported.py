"""Compare local benchmark programs and record their code in an external directory.

AI-authored by OpenAI GPT-6.2 Astra. Run with Python 3, Bender and SBCL.
No timing or instruction-to-instruction correspondence is inferred.
"""
import argparse
import hashlib
import importlib
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
BENCH = ROOT / "bench"

# Disassemble the very thunks passed to the file evaluator, then execute them.
# Include nested definitions; a listing is static, not a dynamic opcode count.
BEN_CAPTURE = r"""
(def args (array/slice (dyn :args) 1))
(def src (args 0))
(def env (make-env))
(put env :args args)
(def log-file (file/open "bender.bytecode" :w))
(var top 0)
(defn dump [d id]
  (file/write log-file (string/format "\nfunction %s %v (slots %d)\n"
                         id (get d :name) (d :slotcount)))
  (eachp [pc instruction] (d :bytecode)
    (file/write log-file (string/format "%d  %08x  %n\n" pc ((d :bytecode-words) pc) instruction)))
  (eachp [i child] (d :defs) (dump child (string id "." i))))
(dofile src :env env :exit true
  :evaluator (fn [thunk &]
               (dump (disasm thunk) (string top))
               (++ top)
               (file/flush log-file)
               (thunk)))
"""

# The original division drivers are silent but assert the final list's length.
# Observe an additional invocation over distinct cells to distinguish both orders.
BEN_DIV_WITNESS = """
(def divide (get-in env [(symbol (os/getenv "DIVIDE_NAME")) :value]))
(var xs nil)
(for i 0 200 (set xs [(- 199 i) xs]))
(var ys (divide xs))
(while ys (print (ys 0)) (set ys (ys 1)))
"""

CPS = """
(defun cps-step (x y z k)
  (if (< y x)
      (lambda ()
        (cps-step (1- x) y z
          (lambda (a)
            (cps-step (1- y) z x
              (lambda (b)
                (cps-step (1- z) x y
                  (lambda (c) (cps-step a b c k))))))))
      (lambda () (funcall k z))))
(defun cpstak ()
  (loop for step = (cps-step 18 12 6 #'identity) then (funcall step)
        while (functionp step) finally (return step)))
(dotimes (i 1000) (format t "~D~%" (cpstak)))
"""

TAKL = """
(defun countdown-list (n)
  (unless (zerop n) (cons n (countdown-list (1- n)))))
(defun shorter (x y)
  (and y (or (null x) (shorter (cdr x) (cdr y)))))
(defun mas (x y z)
  (if (shorter y x)
      (mas (mas (cdr x) y z) (mas (cdr y) z x) (mas (cdr z) x y))
      z))
(let ((x (countdown-list 18)) (y (countdown-list 12)) (z (countdown-list 6)))
  (dotimes (i 1000) (format t "(~{~D~^ ~})~%" (mas x y z))))
"""

DIVIDE = """
(defun divide-iterative (xs)
  (loop with output = nil for rest on xs by #'cddr
        do (push (car rest) output) finally (return output)))
(defun divide-recursive (xs)
  (when xs (cons (car xs) (divide-recursive (cddr xs)))))
(defun run-division (divide)
  (let ((xs (make-list 200)) (result nil))
    (dotimes (i 1000)
      (dotimes (j 300)
        (funcall divide xs) (funcall divide xs) (funcall divide xs)
        (setf result (funcall divide xs))))
    (assert (= 100 (length result)))))
(let ((divide (symbol-function (intern (string-upcase (sb-ext:posix-getenv "DIVIDE_NAME"))))))
  (run-division divide)
  (dolist (x (funcall divide (loop for i below 200 collect i))) (format t "~D~%" x)))
"""

FLIPS = """
(defun flips (scratch)
  (loop for first = (aref scratch 0) while (plusp first)
        do (loop for i below (floor (1+ first) 2)
                 do (rotatef (aref scratch i) (aref scratch (- first i))))
        count t))
(defun permute (n)
  (let ((perm (coerce (loop for i below n collect i) 'vector))
        (scratch (make-array n)) (best-perm (make-array n)) (counts (make-array n))
        (maximum -1) (right n))
    (loop
      (loop while (> right 1) do (setf (aref counts (1- right)) right) (decf right))
      (when (and (/= 0 (aref perm 0)) (/= (1- n) (aref perm (1- n))))
        (let ((current (flips (replace scratch perm))))
          (when (> current maximum) (setf maximum current) (replace best-perm perm))))
      (loop while (< right n) do
        (let ((first (aref perm 0)))
          (dotimes (i right) (setf (aref perm i) (aref perm (1+ i))))
          (setf (aref perm right) first))
        (when (plusp (decf (aref counts right))) (return))
        (incf right))
      (when (= right n) (return maximum)))))
(dotimes (i 10) (format t "~D~%" (permute 10)))
"""

GOLD = """
(defconstant +ratio+ 1.61803399d0)
(defun bracket-step (f finish ax fa bx fb cx fc)
  (if (< fb fc)
      (funcall finish ax fa bx fb cx fc)
      (let* ((r (* (- bx ax) (- fb fc))) (q (* (- bx cx) (- fb fa)))
             (difference (- q r)) (magnitude (max (abs difference) 1d-20))
             (signed (if (minusp difference) (- magnitude) magnitude))
             (ux (- bx (/ (- (* (- bx cx) q) (* (- bx ax) r)) (* signed 2d0))))
             (upper (+ bx (* (- cx bx) 100d0))))
        (flet ((beyond-c ()
                 (let ((vx (+ cx (* (- cx bx) +ratio+))))
                   (bracket-step f finish bx fb cx fc vx (funcall f vx)))))
          (cond ((plusp (* (- bx ux) (- ux cx)))
                 (let ((fu (funcall f ux)))
                   (cond ((< fu fc) (funcall finish bx fb ux fu cx fc))
                         ((> fu fb) (funcall finish ax fa bx fb ux fu))
                         (t (beyond-c)))))
                ((plusp (* (- cx ux) (- ux upper)))
                 (let ((fu (funcall f ux)))
                   (if (< fu fc)
                       (let ((vx (+ ux (* (- ux cx) +ratio+))))
                         (bracket-step f finish cx fc ux fu vx (funcall f vx)))
                       (bracket-step f finish bx fb cx fc ux fu))))
                ((>= (* (- ux upper) (- upper cx)) 0)
                 (bracket-step f finish bx fb cx fc upper (funcall f upper)))
                (t (beyond-c)))))))
(defun bracket (f finish ax bx)
  (let ((fa (funcall f ax)) (fb (funcall f bx)))
    (when (> fb fa) (rotatef ax bx) (rotatef fa fb))
    (let ((cx (+ bx (* (- bx ax) +ratio+))))
      (bracket-step f finish ax fa bx fb cx (funcall f cx)))))
(defun golden (f finish ax bx cx)
  (let* ((r (- +ratio+ 1d0)) (c (- 1d0 r)))
    (labels ((advance (x0 x1 f1 x2 f2 x3)
               (cond ((<= (abs (- x3 x0)) (* 1d-3 (+ (abs x1) (abs x2))))
                      (if (< f1 f2) (funcall finish x1 f1) (funcall finish x2 f2)))
                     ((< f2 f1)
                      (let ((x (+ (* r x2) (* c x3))))
                        (advance x1 x2 f2 x (funcall f x) x3)))
                     (t (let ((x (+ (* r x1) (* c x0))))
                          (advance x0 x (funcall f x) x1 f1 x2))))))
      (if (> (abs (- cx bx)) (abs (- bx ax)))
          (let ((x2 (+ bx (* c (- cx bx)))))
            (advance ax bx (funcall f bx) x2 (funcall f x2) cx))
          (let ((x1 (- bx (* c (- bx ax)))))
            (advance ax x1 (funcall f x1) bx (funcall f bx) cx))))))
(defun square (x) (* x x))
(defun objective (x)
  (+ (square (- x 1.2d0)) (square (- x 2.3d0)) (square (- x 3.4d0)) (square (- x 4.5d0))))
(defun solve-with-callbacks (lo hi)
  (bracket #'objective
    (lambda (ax fa bx fb cx fc)
      (declare (ignore fa fb fc))
      (golden #'objective (lambda (x value) (declare (ignore x)) value) ax bx cx))
    lo hi))
(defun solve-with-lists (lo hi)
  (let ((positions (bracket #'objective #'list lo hi)))
    (second (golden #'objective #'list (first positions) (third positions) (fifth positions)))))
(defun grid-total (solve)
  (let ((eps (make-array 1000)) (result 0d0))
    (dotimes (i 1000) (setf (aref eps i) (/ 1d0 (+ 2d0 i))))
    (dotimes (i 1000)
      (dotimes (j 1000)
        (incf result (funcall solve (- 1d0 (aref eps i)) (+ 5d0 (aref eps j))))))
    result))
(format t "~,10F~%" (grid-total (if (string= "gold" (sb-ext:posix-getenv "WORKLOAD"))
                                    #'solve-with-callbacks #'solve-with-lists)))
"""

# Record each compiled code component once (nested local functions may share
# one). The disassembler includes hex with decoded instructions; .bin is the
# same loaded component's complete text, including alignment and headers.
CL_CAPTURE = r"""
(defvar *seen-components* (make-hash-table :test #'eq))
(defun record-code (fn out)
  (let* ((code (sb-kernel:fun-code-header fn))
         (id (hash-table-count *seen-components*)))
    (unless (gethash code *seen-components*)
      (let ((size (sb-kernel:%code-text-size code)))
        (format out "~%component ~D; ~D text bytes~%" id size)
        (setf (gethash code *seen-components*) t)
        (with-open-file (raw (format nil "component-~D.bin" id) :direction :output
                             :element-type '(unsigned-byte 8) :if-exists :supersede)
          (sb-sys:with-pinned-objects (code)
            (let ((sap (sb-kernel:code-instructions code)))
              (dotimes (i size) (write-byte (sb-sys:sap-ref-8 sap i) raw)))))
        (disassemble code :stream out)))))
(with-open-file (out "sbcl.disasm" :direction :output :if-exists :supersede)
  (with-open-file (in (sb-ext:posix-getenv "PEER_SOURCE"))
    (loop for form = (read in nil in) until (eq form in) do
      (if (and (consp form)
               (member (car form) '(defun defvar defparameter defconstant declaim defpackage in-package)))
          (progn (eval form)
                 (when (eq 'defun (car form))
                   (record-code (symbol-function (second form)) out)))
          (let ((driver (compile nil `(lambda () ,form))))
            (record-code driver out)
            (funcall driver)))))
  (when (sb-ext:posix-getenv "PEER_ENTRY")
    (let ((entry (symbol-function (find-symbol (sb-ext:posix-getenv "PEER_ENTRY"))))
          (work (sb-ext:posix-getenv "PEER_WORKLOAD"))
          (arg (sb-ext:posix-getenv "PEER_ARG")))
      (cond (work (funcall entry work (parse-integer arg)))
            (arg (funcall entry (parse-integer arg)))
            (t (funcall entry))))))
"""


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def private_rows(dest, originals):
    sys.path.insert(0, str(BENCH))
    import full_catalog
    from wpo_c_paired import SMALL_ORACLES
    from micro.panel.ruby_native import CASES as companion

    suite = next(BENCH.glob("*/ports/tak-family.ben")).parents[1].name
    adapter = importlib.import_module(f"{suite}.suite")
    new = {"cpstak": CPS, "takl": TAKL, "div-iter": DIVIDE, "div-rec": DIVIDE,
           "fannkuch": FLIPS, "gold": GOLD, "gold2": GOLD}
    for name in adapter.CASES:
        b = adapter.port_path(name, "bender-loop-jit")
        cl = adapter.port_path(name, "sbcl")
        row = dict(suite=suite, workload=name, args=[], env={})
        if name == "takr" and originals and (originals / "takr.sc").is_file():
            source = originals / "takr.sc"
            folder = dest / "generated"
            folder.mkdir(exist_ok=True)
            b, cl = [adapter.takr.stage(source, folder, arm) for arm in ("bender-loop-jit", "sbcl")]
            row.update(generator_source=str(source), generator_input_sha256=digest(source))
        if b is None:
            reason = "requires external call graph" if name == "takr" else "no Bender port in adapter"
            yield dict(row, status="unpaired", reason=reason)
            continue
        row.update(bender_source=str(b), args=[name] if b.stem.endswith("-family") else [])
        if cl:
            row["sbcl_source"] = str(cl)
        elif name in new:
            row["port"] = new[name]
        if name.startswith("div-"):
            rec = name == "div-rec"
            row.update(env={"DIVIDE_NAME": "divide-recursive" if rec else "divide-iterative"},
                       witness="original silent run and length assertion, then one labelled-cell input",
                       expected="".join(f"{i}\n" for i in (range(0, 200, 2) if rec else range(198, -1, -2))))
        elif name in ("gold", "gold2"):
            row.update(env={"WORKLOAD": name}, relative_tolerance=1e-10)
        elif name in adapter.KNOWN_STDOUT:
            row["expected"] = adapter.KNOWN_STDOUT[name].decode()
        yield row

    game = BENCH / "benchmarksgame"
    for name in full_catalog.SUITES["game"]:
        key = SMALL_ORACLES[name]
        stdin = name in ("revcomp", "k-nucleotide", "regex-redux")
        args = [] if stdin else [key.rsplit(".", 1)[1]]
        row = dict(suite="game", workload=name, args=args,
                   env={"PEER_ENTRY": "GAME-MAIN", **({"PEER_ARG": args[0]} if args else {})},
                   bender_source=str(game / f"{name}.ben"), sbcl_source=str(game / "sbcl" / f"{name}.lisp"),
                   oracle=str(game / "expected" / f"{key}.out"), scope="catalog check size")
        if stdin:
            row["stdin"] = str(game / "expected/input.1000.fa")
        yield row

    for name, (args, expected) in companion.items():
        folder = BENCH / "micro/ruby-native"
        yield dict(suite="ruby-native", workload=name, args=args, expected=expected,
                   env={"PEER_ENTRY": "RUN-WORKERS", "PEER_WORKLOAD": args[0], "PEER_ARG": args[1]}
                   if args else {"PEER_ENTRY": "HELLO"},
                   bender_source=str(folder / ("work.ben" if args else "hello.ben")),
                   sbcl_source=str(Path(__file__).with_name("thread-work.lisp").resolve()))


def run_row(row, out, bender, sbcl, timeout):
    directory = out / row["suite"] / row["workload"]
    directory.mkdir(parents=True)
    b = Path(row["bender_source"])
    if "port" in row:
        cl = directory / "peer.lisp"
        cl.write_text(";;; AI-authored benchmark port by OpenAI GPT-6.2 Astra.\n" + row.pop("port") + "\n")
        row.update(sbcl_source=str(cl), new_peer=True)
    elif "sbcl_source" in row:
        cl = Path(row["sbcl_source"])
    else:
        raise ValueError("no matching Common Lisp source")
    (directory / "capture.ben").write_text(BEN_CAPTURE + (BEN_DIV_WITNESS if "witness" in row else ""))
    (directory / "capture.lisp").write_text(CL_CAPTURE)
    row["source_sha256"] = [digest(b), digest(cl)]
    row["evidence"] = str(directory)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "PEER_", "DIVIDE_"))}
    env.update(LC_ALL="C", BENDER_NO_PROFILE="1", PEER_SOURCE=str(cl), **row["env"])
    if "stdin" in row:
        row["stdin_sha256"] = digest(Path(row["stdin"]))
    commands = {"bender": [bender, "--no-jit", "capture.ben", str(b), *row["args"]],
                "sbcl": [sbcl, "--noinform", "--no-sysinit", "--no-userinit", "--script", "capture.lisp"]}
    outputs = []
    for arm, cmd in commands.items():
        stdout = directory / (arm + ".out")
        with (Path(row.get("stdin", os.devnull)).open("rb") as inp, stdout.open("wb") as log,
              (directory / (arm + ".err")).open("wb") as err):
            subprocess.run(cmd, cwd=directory, env=env, stdin=inp, stdout=log,
                           stderr=err, timeout=timeout, check=True)
        outputs.append(stdout.read_bytes())
    if not re.search(rb"(?m)^\d+  [a-f0-9]{8}  \(", (directory / "bender.bytecode").read_bytes()):
        raise ValueError("missing bytecode words")
    if not re.search(rb"(?im)^;\s*[a-f0-9]+:\s+(?:[a-f0-9]{2})+\s+\S", (directory / "sbcl.disasm").read_bytes()):
        raise ValueError("missing machine instructions")
    if not any(p.stat().st_size for p in directory.glob("component-*.bin")):
        raise ValueError("missing machine text bytes")
    if "relative_tolerance" in row:
        a, bval = map(float, outputs)
        if not (math.isfinite(a) and math.isfinite(bval)
                and math.isclose(a, bval, rel_tol=row["relative_tolerance"])):
            raise ValueError("finite totals disagree")
        row["numeric_results"] = [a, bval]
    else:
        want = Path(row["oracle"]).read_bytes() if "oracle" in row else row.pop("expected").encode()
        if not want or outputs != [want, want]:
            raise ValueError("workload output differs from oracle")
        row.update(output_bytes=len(want), output_sha256=hashlib.sha256(want).hexdigest())
    row["status"] = "matched"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", required=True, type=Path, help="new directory outside checkout")
    p.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    p.add_argument("--originals", type=Path, help="optional canonical benchmark sources (contains takr.sc)")
    p.add_argument("--timeout", type=int, default=600, help="seconds per workload per runtime")
    args = p.parse_args()
    out = args.out.resolve()
    if out == ROOT or ROOT in out.parents:
        p.error("use an external evidence directory")
    out.mkdir(parents=True, exist_ok=False)
    bender = str(args.bender.resolve())
    sbcl = shutil.which("sbcl")
    if not sbcl:
        p.error("SBCL is required")
    report = dict(revision=subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
                  bender=subprocess.check_output([bender, "-v"], text=True).strip(), bender_sha256=digest(Path(bender)),
                  sbcl=subprocess.check_output([sbcl, "--version"], text=True).strip(), machine=platform.machine(),
                  scope="Workload output comparisons and static code captures; no timing.", rows=[])
    failed = False
    for row in private_rows(out, args.originals):
        if "status" not in row:
            try:
                run_row(row, out, bender, sbcl, args.timeout)
            except (OSError, ValueError, subprocess.SubprocessError) as exc:
                row.update(status="failed", reason=str(exc))
                failed = True
        row.pop("expected", None)
        report["rows"].append(row)
        (out / "report.tmp").write_text(json.dumps(report, indent=2) + "\n")
        (out / "report.tmp").replace(out / "report.json")
        print(row["workload"], row["status"], flush=True)
    return failed


if __name__ == "__main__":
    sys.exit(main())
