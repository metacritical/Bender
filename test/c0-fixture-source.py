#!/usr/bin/env python3
"""AI-authored isolated C0 fixture source generation and freshness verification.

Never reads/rebuilds build/c/bender.c or a measured archive. A current-source
bootstrap generates its own amalgamation/image. Manifest hashes cover exact
source inputs, generated artifacts and compiler arguments, not just git HEAD.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inputs(root):
    paths = [root / "Makefile", root / "src/mainclient/shell.c"]
    for directory in ("src/core", "src/include", "src/conf", "src/boot"):
        paths.extend(p for p in (root / directory).rglob("*")
                     if p.is_file() and p.suffix in (".c", ".h", ".ben"))
    paths.extend((root / "test").glob("*compile-escape-report*"))
    paths.extend(p for p in (root / "tools").rglob("*") if p.is_file() and p.suffix == ".ben")
    paths.extend((root / "test/fixtures").glob("native-executor*.ben"))
    paths.extend([root / "test/c/test-compile-escape-report.c",
                  root / "test/c/test-compile-escape-report-native.c",
                  root / "test/c0-fixture-source.py",
                  root / "test/c0-native-runner-negative.py",
                  root / "test/c/test-inline-branch-encoding.c",
                  root / "test/fixtures/inline-branch-encoding.ben"])
    return {str(p.relative_to(root)): digest(p) for p in sorted(set(paths))}


def verify(root, out):
    manifest = json.loads((out / "provenance.json").read_text())
    if manifest["inputs"] != inputs(root):
        raise ValueError("C0 fixture source hash mismatch: regenerate isolated inputs")
    for name, expected in manifest["generated"].items():
        if digest(out / name) != expected:
            raise ValueError("C0 fixture generated hash mismatch: " + name)
    return manifest


def run(command, log, cwd=ROOT, stdout=None):
    with log.open("ab") as stream:
        subprocess.run(command, cwd=cwd, stdout=stdout or stream, stderr=stream, check=True)


def generate(out, cc, flags):
    out.mkdir(parents=True, exist_ok=True)
    if (out / "provenance.json").exists():
        raise ValueError("output already contains provenance; use a new private output directory")
    before = inputs(ROOT)
    makefile = (ROOT / "Makefile").read_text()
    sources = re.search(r"BENDER_CORE_SOURCES=(.*?)\nBENDER_BOOT_SOURCES=", makefile, re.S).group(1)
    boot = re.search(r"BENDER_BOOT_SOURCES=(.*?)\nBENDER_BOOT_HEADERS=", makefile, re.S).group(1)
    files = (sources + boot).replace("\\", " ").split()
    compiler = shlex.split(cc)
    base = ["-std=c99", "-Isrc/include", "-Isrc/conf"]
    bootstrap_flags = ["-O0", "-g", "-DBENDER_BOOTSTRAP", '-DBENDER_BUILD="c0-fixture-source"']
    run(compiler + base + bootstrap_flags + files + ["-lm", "-lpthread", "-ldl", "-o", str(out / "bootstrap")], out / "bootstrap.log")
    with (out / "bender.c").open("wb") as stream:
        run([str(out / "bootstrap"), ".", "BENDER_PATH", "/c0-fixture-no-installed-modules"], out / "bootstrap.log", stdout=stream)
    run(compiler + base + flags + ["-c", str(out / "bender.c"), "-o", str(out / "runtime.o")], out / "runtime-build.log")
    run(compiler + base + flags + ["src/mainclient/shell.c", str(out / "runtime.o"), "-lm", "-lpthread", "-ldl", "-o", str(out / "bender")], out / "runtime-build.log")
    if before != inputs(ROOT):
        raise ValueError("source changed during isolated generation")
    generated = {name: digest(out / name) for name in ("bootstrap", "bender.c", "runtime.o", "bender")}
    manifest = {"version": 1, "inputs": before, "generated": generated,
                "compiler": compiler, "base_flags": base, "bootstrap_flags": bootstrap_flags,
                "fixture_flags": flags, "root": str(ROOT), "purpose": "isolated C0 focused contracts, not benchmark runtime"}
    (out / "provenance.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
    verify(ROOT, out)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=("generate", "verify", "self-test"))
    parser.add_argument("out", type=Path)
    parser.add_argument("--source-root", type=Path, default=ROOT)
    args = parser.parse_args()
    out = args.out.resolve()
    if args.action == "generate":
        generate(out, os.environ.get("CC", "cc"), shlex.split(os.environ.get("C0_TEST_CFLAGS", "-O1 -g -ffp-contract=off")))
    elif args.action == "verify":
        verify(args.source_root.resolve(), out)
    else:
        # No real source is changed: inject old hashes into isolated manifests.
        original = (out / "provenance.json").read_text()
        for section, name in (("inputs", "src/core/bytecode.c"), ("generated", "bender.c")):
            altered = json.loads(original)
            altered[section][name] = "0" * 64
            (out / "provenance.json").write_text(json.dumps(altered))
            try:
                verify(ROOT, out)
            except ValueError:
                pass
            else:
                raise ValueError("stale-generation negative test was accepted")
            finally:
                (out / "provenance.json").write_text(original)
        verify(ROOT, out)
        print("C0 stale source/generated hash rejection passed")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
