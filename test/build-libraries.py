"""AI-authored integration tests for Stage 1's public library build CLI."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
FIXTURE = ROOT / "test/fixtures/wpo-units"
DARWIN = sys.platform == "darwin"
LIB_SUFFIX = ".dylib" if DARWIN else ".so"


def build(work, manifest, *flags, reject=False):
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_"))}
    env.update(XDG_CACHE_HOME=str(work / "cache"), BENDER_NO_PROFILE="1")
    argv = [CLI, "build", manifest, *flags]
    result = subprocess.run(argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
                            capture_output=True, text=True, timeout=120)
    details = f"{argv}: exit {result.returncode}\n{result.stdout}{result.stderr}"
    if reject:
        assert result.returncode > 0, details
    else:
        assert result.returncode == 0, details
        assert "common" not in result.stdout.splitlines(), details


def defined_symbols(work, path, *, dynamic=False):
    if DARWIN:
        flags = ["-U", "-j"]
        if dynamic:
            flags.append("-g")
    else:
        flags = ["--defined-only", "-j"]
        if dynamic:
            flags.append("-D")
    output = subprocess.check_output(["/usr/bin/nm", *flags, path], cwd=work,
                                     text=True, timeout=30)
    names = {line.strip() for line in output.splitlines()
             if line.strip() and not line.rstrip().endswith(":")}
    return {name.removeprefix("_") for name in names} if DARWIN else names


def check_artifact(work, artifact, mode, prefix):
    if mode == "--shared":
        header = artifact / f"{prefix}.h"
        image = artifact / f"lib{prefix}{LIB_SUFFIX}"
        assert set(artifact.iterdir()) == {header, image}, artifact
        symbols = {f"bender_{prefix}_{name}"
                   for name in ("open", "close", "call_common_twice")}
        declarations = header.read_text()
        assert all(f"{name}(" in declarations for name in symbols), header
        assert f"BENDER_WPO_{prefix.upper()}_ABI_VERSION" in declarations, header
        exports = defined_symbols(work, image, dynamic=True)
        assert exports == symbols, (image, exports)
    else:
        image = artifact
        if mode == "--static":
            members = subprocess.check_output(["/usr/bin/ar", "t", image], cwd=work,
                                              text=True, timeout=30)
            assert members.strip(), image

    definitions = defined_symbols(work, image)
    assert "main" not in definitions, (image, definitions)
    if mode != "--shared":
        assert f"bender_{prefix}_new" in definitions, (image, definitions)


def main():
    if not (DARWIN or sys.platform.startswith("linux")):
        raise SystemExit("build-libraries requires Darwin or Linux")
    with tempfile.TemporaryDirectory(prefix="bender-library-cli-") as tmp:
        work = Path(tmp)
        inputs = Path("manifest files")
        outputs = Path("output files")
        (work / inputs).mkdir()
        (work / outputs).mkdir()
        manifest = inputs / "library.ben"
        explicit_manifest = inputs / "demo input.ben"
        shutil.copyfile(FIXTURE / "library.ben", work / manifest)
        shutil.copyfile(FIXTURE / "library.ben", work / explicit_manifest)
        shutil.copyfile(FIXTURE / "common.ben", work / inputs / "common.ben")

        before = set((work / inputs).iterdir())
        for flags in (
            ("--object", "--static"), ("--static", "--shared"), ("--shared", "--object"),
            ("--object", "--wpo"), ("--static", "--wpo"), ("--shared", "--wpo"),
            ("--object", "--dev"), ("--static", "--release"), ("--shared", "--production"),
        ):
            build(work, manifest, *flags, reject=True)
            assert set((work / inputs).iterdir()) == before, flags
        build(work, inputs / "common.ben", "--prefix", "demo", reject=True)
        assert set((work / inputs).iterdir()) == before

        for mode, default_name, explicit_name in (
            ("--object", "library.o", "demo output.o"),
            ("--static", "library.a", "demo output.a"),
            ("--shared", "library-api", "demo output api"),
        ):
            build(work, manifest, mode)
            check_artifact(work, work / inputs / default_name, mode, "library")
            output = outputs / explicit_name
            build(work, explicit_manifest, mode, "--prefix", "demo", "-o", output)
            check_artifact(work, work / output, mode, "demo")

        source = inputs / "math.ben"
        (work / source).write_text("(defn twice [x] (+ x x))\n(defn half [x] (/ x 2))\n")
        build(work, source, "--shared", "--export", "twice", "--export", "half")
        image = work / inputs / "math-api" / f"libmath{LIB_SUFFIX}"
        assert defined_symbols(work, image, dynamic=True) == {
            "bender_math_open", "bender_math_close",
            "bender_math_call_api_twice", "bender_math_call_api_half"}
        obj = work / inputs / "math.o"
        obj.write_bytes(b"keep")
        for flags in [("--export", "missing"), ("--export", "half", "--export", "half"),
                      ("--export",), ("--export", "half", "-o", "math.a")]:
            build(work, source, "--object", *flags, reject=True)
            assert obj.read_bytes() == b"keep"

        # Refuse an empty destination as well as an already published library.
        empty = work / outputs / "empty api"
        empty.mkdir()
        build(work, manifest, "--shared", "-o", empty, reject=True)
        assert not list(empty.iterdir()), empty

        published = work / outputs / "demo output api"
        contents = {entry.name: entry.read_bytes() for entry in published.iterdir()}
        build(work, explicit_manifest, "--shared", "--prefix", "demo", "-o", published,
              reject=True)
        assert {entry.name: entry.read_bytes() for entry in published.iterdir()} == contents

    print("build libraries: object, static and shared CLI checks passed")


if __name__ == "__main__":
    main()
