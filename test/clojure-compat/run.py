"""AI-authored runner for the pinned portable Clojure test-suite pilot."""

import hashlib
import pathlib
import subprocess
import sys
import tempfile

REVISION = "fe53015230bebc5b3fa76fabd6fd4c2118a072f6"
FILES = {
    # SHA-256 and assertion count (checked against Babashka).
    "and.cljc": ("7f6a9c13abe332dc60bfa20441c78f221871ab8624af636a119e4c8d0e89804a", 20),
    "or.cljc": ("e2f9a9621961639c8061f15ce1eef9f3eba36ea0c28d1b8620d67512fe8c1026", 20),
    "if_not.cljc": ("9303734e082ded4aa9f2c077fb55ed5d7b4b7671c5ca2391727c6b85faf0411e", 13),
    "if_some.cljc": ("72061f8427f6b24053a8fd36b5228a52b79fd21ae50aeccb422d6c268fab9733", 25),
    "when_some.cljc": ("f4f9fbb40f45cdc208727bdc2038a1d457afc9b5cbfc461d8f8732f80cec6dfa", 16),
    "loop.cljc": ("4e7250076a874415864198215c113af7c1e1c77892d831a2f55fe7a86ac92c2e", 49),
}
BASE = f"https://raw.githubusercontent.com/clojurenative/clojure-test-suite/{REVISION}/test/clojure/core_test"


def run(bender, directory, download):
    script = pathlib.Path(__file__).with_name("run.ben")
    command = [bender, str(script)]
    for name, (expected, count) in FILES.items():
        path = directory / name
        if download:
            subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                            "--max-time", "30", "--output", str(path), f"{BASE}/{name}"],
                           check=True)
        if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f"{path}: does not match upstream revision {REVISION}")
        command.extend((str(path), str(count)))
    return subprocess.call(command)


if __name__ == "__main__":
    try:
        if len(sys.argv) == 3:
            sys.exit(run(sys.argv[1], pathlib.Path(sys.argv[2]), download=False))
        with tempfile.TemporaryDirectory(prefix="bender-clojure-tests-") as tmp:
            sys.exit(run(sys.argv[1], pathlib.Path(tmp), download=True))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
