"""Check actual Clang MSVC driver arguments and the COFF object's CRT requests.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


def main():
    # Ask the module used by --aot. Keep the local runtime archive explicit
    # while leaving the Windows SDK libraries off the filesystem.
    query = """
    (def pe (dofile "tools/aot-pe.ben" :env (make-env)))
    (def win ((get-in pe ['target :value]) :windows "sample root" "app"))
    (each arg [(win :cc) #@(win :compile) (win :archive) #@(win :libs)] (print arg))
    """
    args = subprocess.check_output(
        [Path(sys.argv[1]).resolve(), "--no-jit", "-e", query], text=True
    ).splitlines()
    compiler, *opts = args
    assert compiler == "clang"
    cc = [os.environ.get("CLANG", compiler), "--target=x86_64-pc-windows-msvc"]
    archive = "sample root/build/libbender.lib"
    split = opts.index(archive)
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / archive).parent.mkdir(parents=True)
        (root / archive).touch()
        (root / "main.c").write_text("int main(void) { return 0; }\n")
        (root / "native.c").write_text("int kernel(int x) { return x + 1; }\n")
        for name in ("main", "native"):
            subprocess.run([*cc, *opts[:split], "-c", name + ".c", "-o", name + ".obj"],
                           cwd=root, check=True)
            obj = (root / (name + ".obj")).read_bytes().lower()
            assert obj[:2] == b"\x64\x86" and b".drectve" in obj
            assert b"/defaultlib:msvcrt.lib" in obj and b"/defaultlib:oldnames.lib" in obj
            assert b"libcmt" not in obj
        for inputs in (["main.c"], ["main.c", "native.c"]):
            cmd = [*cc, "-###", *opts[:split], *inputs, *opts[split:], "-o", "app.exe"]
            p = subprocess.run(cmd, cwd=root, text=True, capture_output=True)
            assert p.returncode == 0, p.stderr
            link, = [shlex.split(line) for line in p.stderr.splitlines() if '"link.exe"' in line]
            assert archive in link and "/opt:noicf" in link
            assert all("libcmt" not in arg.lower() for arg in link), link
            for lib in ("ws2_32", "mswsock", "psapi", "advapi32"):
                assert link.count(lib + ".lib") == 1, link
    print("PASS plain and hybrid MSVC driver plans, SDK imports and dynamic CRT directives")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("This test requires Python assertions.")
    main()
