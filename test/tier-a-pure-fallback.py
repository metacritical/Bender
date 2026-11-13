#!/usr/bin/env python3
"""AI-authored focused Tier-A guard-before-call emission regression.

This driver deliberately does not build a runtime or run unsafe legacy inputs.
Pass a source-matched profiling-enabled bender. All generated inputs, profiles,
commands, stdout/stderr, and results are retained in a unique artifact directory.
The existing isolated SIGABRT baseline is not repeated here.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


BODY = (b'(defn half {:hint {:params [:long :long] :returns :long}} [a b] (div a b))\n'
        b'(print (half 7 2) " " (half 9 4))\n')
BODY_SHA = "98feb809b823531edb5f94d58f633de46f17cf23b4ea0d71e15b3a86054fdc5d"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bender", required=True, type=Path)
    parser.add_argument("--artifacts-parent", required=True, type=Path)
    parser.add_argument("--result-file", type=Path, help="also write machine-readable producer paths")
    options = parser.parse_args()
    if not __debug__:
        parser.error("Python assertions required; remove -O/PYTHONOPTIMIZE")
    repo = Path(__file__).resolve().parents[1]
    bender = options.bender.resolve(strict=True)
    parent = options.artifacts_parent.resolve(strict=True)
    root = Path(tempfile.mkdtemp(prefix="tier-a-guard-", dir=parent))
    fixture = root / (root.name + "-half.ben")
    fixture.write_bytes(BODY)
    assert digest(fixture) == BODY_SHA
    native = root / "generated-native"
    profile = root / (root.name + "-profile.jdn")
    env = os.environ.copy()
    # This is a profiling correctness run, never a timing measurement.
    env.pop("BENDER_NO_PROFILE", None)
    env.update(BENDER_LANES="0", BENDER_PROFILE="1",
               BENDER_PROFILE_OUT=str(profile), XDG_CACHE_HOME=str(root / "cache"),
               BENDER_AOT_TEST_ROOT=str(root / "aot"))
    commands = []
    result = {"artifact_root": str(root), "status": "running",
              "source": str(fixture), "native": str(native),
              "source_sha256": BODY_SHA, "bender_sha256": digest(bender),
              "callgraph_sha256": digest(repo / "tools/callgraph.ben"),
              "callgraph_modules_sha256": {p.name: digest(p) for p in
                                           sorted((repo / "tools").glob("callgraph-*.ben"))},
              "mkimage_sha256": digest(repo / "tools/mkimage.ben")}

    def run(label, argv):
        command = {"label": label, "argv": list(map(str, argv)), "cwd": str(repo)}
        commands.append(command)
        with (root / (label + ".out")).open("wb") as out, \
                (root / (label + ".err")).open("wb") as err:
            completed = subprocess.run(command["argv"], cwd=repo, env=env,
                                       stdout=out, stderr=err, check=False)
        command["returncode"] = completed.returncode
        command["signal"] = -completed.returncode if completed.returncode < 0 else None
        (root / "commands.json").write_text(json.dumps(commands, indent=2) + "\n")
        assert completed.returncode == 0, f"{label} failed: {completed.returncode} ({root})"
        return (root / (label + ".out")).read_text()

    try:
        output = run("profile", [bender, fixture])
        assert output.strip() == "3 2", "unchanged valid workload output"
        assert profile.is_file(), "actual VM profile required"
        run("emit", [bender, repo / "tools/callgraph.ben", fixture,
                     "--profile", profile, "--emit-native-lib", native])
        code = (native / "native.c").read_text()
        # First expected preimplementation failure: no protected manifest exists.
        manifest = native / "native-protected.jdn"
        assert manifest.is_file(), "protected original identity manifest missing"
        raw = re.findall(r"static\s+int64_t\s+(n_guard_[0-9]+_raw)\s*\(", code)
        assert len(raw) == 1, "one private id-based raw entry, completed once"
        assert len(re.findall(r"\b" + re.escape(raw[0]) + r"\s*\(", code)) == 2, \
            "only the guarded wrapper may call the raw kernel"
        assert not re.search(r"(?m)^int64_t\s+half\s*\(", code), "no public raw alias"
        for token in ("isfinite(", "trunc(", "signbit(", "bender_call("):
            assert token in code, "missing guarded fallback component: " + token
        assert '"half", half_wrapper' not in code, "no early global plain-wrapper publication"
        result.update(status="passed", native_sha256=digest(native / "native.c"),
                      manifest_sha256=digest(manifest), raw_symbol=raw[0])
    except BaseException as error:
        result.update(status="failed", failure=str(error))
        raise
    finally:
        (root / "result.json").write_text(json.dumps(result, indent=2) + "\n")
        if options.result_file:
            options.result_file.write_text(json.dumps(result, indent=2) + "\n")
        print("Tier-A focused artifacts:", root, flush=True)


if __name__ == "__main__":
    main()
