"""AI-authored build step: pin the active Darwin compiler, linker and SDK."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def pin(output):
    with tempfile.TemporaryDirectory(prefix="bender-desktop-select-") as home:
        env = {"PATH": "/usr/bin:/bin", "LANG": "C", "LC_ALL": "C",
               "HOME": home, "TMPDIR": home}

        def select(*argv):
            result = subprocess.run(argv, cwd=home, env=env, stdin=subprocess.DEVNULL,
                                    stdout=subprocess.PIPE, timeout=10, check=True)
            value = os.fsdecode(result.stdout.rstrip(b"\n"))
            if not value.startswith("/") or any(c in value for c in "\n\r\0") or len(value) > 4096:
                raise ValueError("unexpected Darwin toolchain selection")
            return Path(value).resolve(strict=True)

        xcrun = "/usr/bin/xcrun"
        clang = select(xcrun, "--find", "clang")
        ld = select(xcrun, "--find", "ld")
        sdk = select(xcrun, "--show-sdk-path")
        resource = select(clang, "--no-default-config", "-print-resource-dir")
        if (not clang.is_file() or not ld.is_file() or not sdk.is_dir()
                or not all((resource / name).is_dir() for name in ("include", "lib"))):
            raise ValueError("unrecognized Darwin toolchain or resource directory")
        selection = dict(format=1, clang=str(clang), ld=str(ld), sdk=str(sdk), resource=str(resource))

    # A launcher sees an old complete selection or the new one, never part of
    # a refresh. The paths are part of the trusted runner sidecar.
    fd, stage = tempfile.mkstemp(prefix=".toolchain-", dir=output.parent)
    try:
        with os.fdopen(fd, "w", encoding="ascii") as stream:
            json.dump(selection, stream, sort_keys=True)
            stream.write("\n")
        os.replace(stage, output)
    finally:
        try:
            os.unlink(stage)
        except FileNotFoundError:
            pass


if __name__ == "__main__":
    try:
        pin(Path(sys.argv[1]))
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit(f"bender-jit: cannot pin desktop toolchain: {exc}")
