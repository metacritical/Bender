"""AI-authored hosted image regression. Run with `make test-bender-machine`."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
DEMO = ROOT / "experiments/bender-machine/demo.ben"
EXPECTED = b"8 blocks of 32 bytes\nok\nhello from the Bender Machine\n"


def main() -> None:
    vm = Path(sys.argv[1]).resolve()
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_TOOLS=str(ROOT / "tools"))

    def run(command, cwd, timeout):
        result = subprocess.run(command, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=timeout)
        if result.returncode:
            sys.stderr.buffer.write(result.stdout + result.stderr)
            raise SystemExit(result.returncode)
        return result.stdout

    with tempfile.TemporaryDirectory(prefix="bender-machine-image-") as scratch:
        image = Path(scratch) / "machine"
        source_out = run([vm, "--no-jit", DEMO], scratch, 30)
        run([vm, "--aot", DEMO, "--no-jit", "-o", image], scratch, 120)
        image_out = run([image], scratch, 30)
        if source_out != EXPECTED or image_out != EXPECTED:
            raise SystemExit(f"Unexpected transcripts: source={source_out!r}, image={image_out!r}")
    print("Bender Machine: source and embedded-bytecode images match")


if __name__ == "__main__":
    main()
