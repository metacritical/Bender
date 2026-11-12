#!/usr/bin/env python3
"""AI-authored two-leaf partial-manifest-removal regression; keeps all artifacts."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("compiler", type=Path)
parser.add_argument("artifacts_parent", type=Path)
parser.add_argument("--result-file", type=Path)
options = parser.parse_args()
if not __debug__:
    parser.error("Python assertions required; remove -O/PYTHONOPTIMIZE")
repo = Path(__file__).resolve().parents[1]
compiler = options.compiler.resolve(strict=True)
root = Path(tempfile.mkdtemp(prefix="tier-a-membership-", dir=options.artifacts_parent))
source = root / (root.name + ".ben")
source.write_text('(defn half {:hint {:params [:long :long] :returns :long}} [a b] (div a b))\n'
                  '(defn quarter {:hint {:params [:long :long] :returns :long}} [a b] (div a b))\n'
                  '(print (half 7 2) " " (quarter 9 4))\n')
env = dict(os.environ, BENDER_PROFILE="1", BENDER_PROFILE_OUT=str(root / "profile.jdn"),
           BENDER_LANES="0", XDG_CACHE_HOME=str(root / "cache"))
env.pop("BENDER_NO_PROFILE", None)
journal = []

def run(label, args):
    cmd = [str(compiler), *map(str, args)]
    with (root / (label + ".out")).open("wb") as out, (root / (label + ".err")).open("wb") as err:
        p = subprocess.run(cmd, cwd=repo, env=env, stdout=out, stderr=err)
    journal.append({"argv": cmd, "exit": p.returncode})
    (root / "commands.json").write_text(json.dumps(journal, indent=2) + "\n")
    return p.returncode

try:
    assert run("profile", [source]) == 0
    assert run("emit", [repo / "tools/callgraph.ben", source, "--profile", root / "profile.jdn",
                        "--emit-native-lib", root / "native"]) == 0
    assert run("full", [repo / "tools/mkimage.ben", source, root / "full.c", "--native",
                        root / "native/native-names.txt"]) == 0
    # Use the language parser, not textual guessing, and preserve full original.
    mutation = root / "remove-one.ben"
    mutation.write_text('(def p "' + str(root / 'native/native-protected.jdn') + '")\n'
                        '(def m ((parse-all (slurp p)) 0))\n'
                        '(assert (= 2 (length (m :entries))))\n'
                        '(spit (string p ".original") (slurp p))\n'
                        '(spit p (string/format "%j" (merge m {:entries [((m :entries) 0)]})))\n')
    assert run("remove-one", [mutation]) == 0
    status = run("partial", [repo / "tools/mkimage.ben", source, root / "partial.c", "--native",
                             root / "native/native-names.txt"])
    assert status != 0 and not (root / "partial.c").exists(), "partial protected membership published an image"
    if options.result_file:
        options.result_file.write_text(json.dumps({"artifact_root": str(root),
            "source": str(source), "full_manifest": str(root / "native/native-protected.jdn.original")}, indent=2) + "\n")
    print("partial protected membership: rejected")
finally:
    print("Membership artifacts:", root)
