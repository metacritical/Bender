"""Check tree and Vec3 representations and two same-definition closures.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess

import applications as app

PEER = app.HERE / "layout-peers.lisp"
LAYOUTS = {"record": "xyz", "array": "vector", "table": "xyz-table"}


def cases():
    for mode, constructor in LAYOUTS.items():
        for depth in (0, 1, 7, 13):
            yield "tree", [mode, depth], f"(walk-{mode} (build-{mode} {depth}))"
        for n in (0, 1, 127, 128, 129, 10000):
            yield "vec3", [mode, n], (
                f"(step-{mode} ({constructor} 1d0 2d0 3d0) ({constructor} 0.5d0 -0.5d0 0.25d0) {n})")
    for n, rounds in ((1, 1), (32, 8), (4096, 7), (32768, 1)):
        yield "closure-load", [n, rounds], f"(closure-load {n} {rounds})"


def expected(name, args, answer):
    mode, n = args
    if name == "tree":
        if int(answer) != 2 ** (n + 1) - 1:
            raise ValueError("bad tree count")
        return f"{mode} nodes {answer}\n"
    if name == "closure-load":
        size, rounds = args
        if int(answer) != rounds * size * (size + 9):
            raise ValueError("bad closure checksum")
        return f"n={size} rounds={rounds} checksum={answer}\n"
    # SBCL prints round-trippable doubles. Apply the source's %.12g format
    # once, after the final update, to compare the observable coordinates.
    if not (answer.startswith("(") and answer.endswith(")")):
        raise ValueError(answer)
    x, y, z = (float(token.lower().replace("d", "e")) for token in answer[1:-1].split())
    return f"{mode} {x:.12g} {y:.12g} {z:.12g}\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    out = parser.parse_args().out.resolve()
    if app.ROOT == out or app.ROOT in out.parents:
        parser.error("use an external output directory")
    out.mkdir(parents=True)
    app.ENV.update(BENDER_JIT="off", XDG_CACHE_HOME=str(out / "cache"))
    version = app.capture(out, "version", [app.BENDER, "-v"]).strip()
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=app.ROOT, text=True).strip()
    if head[:9] not in version:
        raise ValueError("rebuild the current Bender revision")
    fasl = out / "layouts.fasl"
    app.run(out, "compile", [*app.SBCL, "--eval",
            f'(assert (not (nth-value 2 (compile-file {json.dumps(str(PEER))} '
            f':output-file {json.dumps(str(fasl))}))))'])
    sbcl = [*app.SBCL, "--load", fasl]
    names = [f"{prefix}-{mode}" for mode in LAYOUTS for prefix in ("build", "walk", "step")]
    names.extend(["make-capturing-loop", "closure-load"])
    listing = app.capture(out, "sbcl", [*sbcl, "--eval", f"(mapc #'disassemble '({' '.join(names)}))",
                                        "--eval", "(disassemble (make-capturing-loop 3d0))"])
    sections = re.split("^; disassembly for ", listing, flags=re.M)[1:]
    if (len(sections) != len(names) + 1 or "LAMBDA" not in sections[-1]
            or any(not s.startswith(name.upper() + "\n") for s, name in zip(sections, names))
            or any(not re.search(r"^;\s*[0-9A-F]+:.*\b[0-9A-F]{8}\b", s, re.M) for s in sections)):
        raise ValueError("incomplete SBCL disassembly")
    forms = " ".join(f'(format t "~s~%" {expr})' for _, _, expr in cases())
    answers = app.capture(out, "answers", [*sbcl, "--eval", f"(progn {forms})"]).splitlines()
    if len(answers) != len(list(cases())):
        raise ValueError("missing SBCL answer")
    report = dict(revision=head, version=version, sbcl_source=app.sha(PEER),
                  sbcl_listing=app.sha(out / "sbcl.log"), sources={}, cases=[])
    for path in ("micro/records/tree", "micro/records/vec3", "cross-runtime/closure-load"):
        source = app.BENCH / (path + ".ben")
        folder = out / source.stem
        folder.mkdir()
        info = report["sources"][source.stem] = dict(source=str(source.relative_to(app.ROOT)),
               sha256=app.sha(source), definitions=app.bytecode(folder, source))
        commands = {"vm": [app.BENDER, "--no-jit", source]}
        for mode in ("c", "direct"):
            info[mode] = app.aot(folder, source, mode)
            commands[mode] = [folder / mode]
        for i, ((name, args, expr), answer) in enumerate(zip(cases(), answers)):
            if name != source.stem:
                continue
            oracle = expected(name, args, answer)
            case = dict(source=name, args=args, expression=expr, sbcl=answer, expected=oracle, outputs={})
            report["cases"].append(case)
            for mode, command in commands.items():
                actual = app.capture(folder, f"{i}-{mode}", [*command, *args])
                case["outputs"][mode] = actual
                app.write_json(out / "results.json", report)
                if actual != oracle:
                    raise ValueError((name, mode, args, actual, oracle))
    print(len(report["cases"]), "shared inputs matched SBCL on VM, C and direct")


if __name__ == "__main__":
    main()
