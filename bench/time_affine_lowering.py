"""Time the images from check_affine_lowering.py on one shared input.

Whole-process elapsed time, including SBCL image startup. Every launch checks
the complete binary64 result. AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import json
import os
from pathlib import Path
from statistics import median
import subprocess
from time import perf_counter_ns

from check_affine_lowering import LISP, check


def measure(out):
    check((out / "outputs.txt").is_file(), "run the lowering check first")
    sbcl = out / "sbcl-app"
    check(not sbcl.exists() and not (out / "times.json").exists(), "use a fresh check directory")
    subprocess.run(["sbcl", "--noinform", "--no-userinit", "--no-sysinit", "--non-interactive",
                    "--eval", LISP, "--eval", """
        (defun main ()
          (destructuring-bind (x y z n) (cdr sb-ext:*posix-argv*)
            (flet ((number (s) (float (parse-integer s) 1d0)))
              (let ((v (affine-step (number x) (number y) (number z) (number n))))
                (format t "~(~16,'0X~)~%" (ldb (byte 64 0) (sb-kernel:double-float-bits v)))))))
        """, "--eval", '(sb-ext:save-lisp-and-die "sbcl-app" :executable t :toplevel #\'main)'],
                   cwd=out, capture_output=True, check=True)
    args = ["0", "1", "1", "32000000"]
    arms = ("plain", "app", "boxed", "sbcl-app")
    # Two balanced four-block sets: each image occupies each position twice.
    orders = [arms]
    for sequence in (arms, arms[::-1]):
        orders.extend(sequence[i:] + sequence[:i] for i in range(len(sequence)))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env["BENDER_NO_PROFILE"] = "1"
    blocks = []
    for order in orders:
        ns = {}
        before = os.getloadavg()[0]
        for arm in order:
            start = perf_counter_ns()
            p = subprocess.run([out / arm, *args], env=env, cwd=out, capture_output=True, check=True, timeout=180)
            ns[arm] = perf_counter_ns() - start
            check(p.stdout == b"417e848000000000\n", f"{arm}: incorrect output: {p.stdout!r}")
        blocks.append(dict(ns=ns, load_before=before, load_after=os.getloadavg()[0]))
    ms = {arm: median(b["ns"][arm] for b in blocks[1:]) / 1e6 for arm in arms}
    (out / "times.json").write_text(json.dumps(dict(args=args, warmups=1, blocks=blocks,
                                                     median_ms=ms), indent=2) + "\n")
    print(ms)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="completed lowering-check directory")
    measure(parser.parse_args().out.resolve())
