"""Compare the three extended N-body variants at printed precision on Apple Silicon.

Collect the actual VM, SBCL, C and linked executor listings. The stock SBCL
port cubes distance and the stock C port rescales units, so this does not
establish equality of intermediate bits. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from pathlib import Path
import re
import subprocess

import applications as app
from application_shapes import disassemble

NB = app.BENCH / "micro/extended/nbody"
SIZES = (0, 1, 17, 1000, 10000)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    out = parser.parse_args().out.resolve()
    out.mkdir(parents=True)
    app.ENV.update(BENDER_NUM_THREADS="1", BENDER_JIT="off", XDG_CACHE_HOME=str(out / "cache"))
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=app.ROOT, text=True).strip()
    version = app.capture(out, "version", [app.BENDER, "-v"]).strip()
    if revision[:9] not in version:
        raise ValueError("rebuild the current Bender revision")
    source = NB / "sbcl/1.cl"
    peer = [*app.SBCL, "--load", source]
    names = ["offset-momentum", "applyforces", "advance", "energy", "nbody"]
    listing = app.capture(out, "sbcl", [*peer, "--eval", f"(mapc #'disassemble '({' '.join(names)}))"])
    if any(f"; disassembly for {name.upper()}" not in listing for name in names):
        raise ValueError("missing SBCL function")
    report = dict(revision=revision, version=version, sbcl=app.sha(source), c={}, variants={}, outputs={})
    commands = {"sbcl": lambda n: [*peer, "--eval", f"(nbody {n})"]}
    for tag, c, symbols in (("stock", NB / "c/2.c", ["main", "advance"]),
                            ("scalar", app.BENCH / "benchmarksgame/ports/c/nbody.c", ["main"])):
        app.run(out, f"{tag}-build", ["clang", "-O3", "-ffp-contract=off", "-fno-fast-math",
                                     c, "-o", out / tag, "-lm"])
        disassemble(app.capture, out, out / tag, tag, symbols)
        report["c"][tag] = app.sha(c)
        commands[tag] = lambda n, exe=out / tag: [exe, n]
    failures = []
    for name in ("nbody", "nbody-idiomatic", "nbody-records"):
        folder = out / name
        folder.mkdir()
        src = NB / "bender" / f"{name}.ben"
        row = report["variants"][name] = dict(sha256=app.sha(src), definitions=app.bytecode(folder, src))
        commands[name + "-vm"] = lambda n, src=src: [app.BENDER, "--no-jit", src, n]
        for arm in ("c", "direct"):
            try:
                row[arm] = app.aot(folder, src, arm)
            except ValueError as e:
                failures.append(str(e))
                continue
            commands[f"{name}-{arm}"] = lambda n, exe=folder / arm: [exe, n]
    for n in SIZES:
        values = report["outputs"][n] = {}
        for label, command in commands.items():
            text = app.capture(out, f"{label}-{n}", command(n))
            if not re.fullmatch(r"(?:-?\d+\.\d{9}\n){2}", text):
                raise ValueError((label, n, text))
            values[label] = text
        expected = NB / "expected" / f"{n}_out"
        if expected.exists():
            values["fixture"] = expected.read_text()
        if len(set(values.values())) != 1:
            failures.append(f"output mismatch at {n}")
    app.write_json(out / "report.json", dict(report, failures=failures))
    if failures:
        raise ValueError(failures)
    print(len(commands) * len(SIZES), "matching process outputs;",
          {name: row["direct"]["direct_bodies"] for name, row in report["variants"].items()})


if __name__ == "__main__":
    main()
