"""Exercise linked image selection, VM fallback and open applications.
AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
cli = root / "build/bender"
env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
env.update(BENDER_NO_PROFILE="1", BENDER_TOOLS=str(root / "tools"), BENDER_PATH=str(root / "lib"))


def run(*args, extra=None, data=b"", status=0):
    p = subprocess.run(args, cwd=tmp, env={**env, **(extra or {})}, input=data,
                       capture_output=True, timeout=120)
    assert p.returncode == status, (args, p.returncode, p.stderr[-1200:])
    return p.stdout, p.stderr


def build(label, source, eligible, flags=("--no-jit", "--no-pgo"), enable=True):
    exe = tmp / label
    run(cli, "build", source, "--production", "--backend", "c", "--no-incremental",
        *flags, "-o", exe, extra={"BENDER_WPO_CLOSED_IMAGE": str(int(enable))})
    code = exe.with_suffix(".c").read_text()
    match = re.search(r"static const unsigned char helper\[\] = \{([^}]+)\}", code)
    assert bool(match) == eligible, label
    if match:
        # This fails when the launcher preprocessor discards the helper.
        helper = bytes(map(int, match[1].strip().rstrip(",").split(",")))
        assert len(helper) > 64 and helper in exe.read_bytes()
    return exe, code.split("bender_aot_image[] = {")[1].split("};")[0]


with tempfile.TemporaryDirectory(dir=root / "build") as path:
    tmp = Path(path)
    env["XDG_CACHE_HOME"] = str(tmp / "cache")
    game = root / "bench/benchmarksgame"
    src = game / "revcomp.ben"
    closed, image = build("small", src, True)
    ordinary, baseline = build("full", src, False, enable=False)
    assert baseline == image
    for data in [b"", b">n\nAcgt\n>two\nA\x00\xff\n", b">z\n" + b"ACTg" * 65537 + b"\n"]:
        expected = run(cli, "--no-jit", src, data=data)[0]
        for settings in ({}, {"BENDER_NATIVE_FORCE_DEOPT": "1"}, {"BENDER_TIMESLICE": "1",
                         "BENDER_QUANTUM_REFILL": "0"}, {"BENDER_GC_VERIFY": "1", "BENDER_HEAP_VERIFY": "1"}):
            assert run(closed, data=data, extra=settings)[0] == expected
        assert run(ordinary, data=data)[0] == expected
    probe = "(print (sum (map inc [1 2 3])))"
    assert run(closed, "arg", "-e", probe)[0] == run(ordinary, "-e", probe)[0] == b"9\n"
    assert run(closed, "--work-profile", "-", status=2) == run(ordinary, "--work-profile", "-", status=2)
    app = tmp / "args.ben"
    app.write_text('(defn main [&] (print (get (dyn :args) 1)))\n')
    args, _ = build("arguments", app, True)
    assert run(args, "hey")[0] == b"hey\n"
    open_app = tmp / "open.ben"
    open_app.write_text("(print (function? (get (get (curenv) 'map) :value)))\n")
    opened, _ = build("open", open_app, False)
    assert run(opened)[0] == b"true\n"
    build("jit", src, False, flags=("--no-pgo",))
    build("feedback", src, False, flags=("--no-jit",))
    build("disabled", src, False, flags=("--no-jit", "--no-pgo", "--no-wpo"))
    error_case = tmp / "error.ben"
    error_case.write_text('(print (+ (scan-number "bad") 1))\n')
    fast_error, _ = build("error-small", error_case, True)
    full_error, _ = build("error-full", error_case, False, enable=False)
    assert run(fast_error, status=1) == run(full_error, status=1)
    print("PASS closed images: payload, linked helper, bytes, VM, deopt, GC, arguments, open fallback and errors")
