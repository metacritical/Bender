"""Compare available idiomatic and record ports to the extended SBCL peers.

Use the reviewed inputs and comparators. Keep different implementations
separate from the base workload count. AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from pathlib import Path
import subprocess

import standard as suite
from standard_capture import ROOT, VM, EXT, artifact, bytecode, launch, native, sbcl_build, write


def check(name, dest):
    bench = suite.MANIFEST["benchmarks"][name]
    bend, peer = (suite.entry(name, lang) for lang in ("bender", "sbcl"))
    base, lisp = map(suite.source, (bend, peer))
    expected = EXT / bench["expected"]["check"]
    data = {"json-serde": ["sample.json"], "sha256": ["data.txt"]}.get(name, [])
    inputs = [EXT / name / "data" / file for file in data]
    suite.check_pins([base, lisp, expected, *inputs, EXT / "manifest.json", EXT / "panel-work-policy.json"])
    args = bench["check"]
    env = suite.environment(dest)
    row = dict(name=name, args=args, inputs=[artifact(f) for f in inputs], expected=artifact(expected),
               sbcl_source=artifact(lisp), variants={}, problems=[])

    def replay(folder, src, mode, template, code=None):
        folder.mkdir(exist_ok=True)
        cwd = Path(template["cwd"].format(out=folder, ext=EXT))
        result = launch(mode, src, folder, args, cwd, env, code)
        comparator = template.get("check_override") or bench["cmp"]
        result.update(comparator=comparator, tolerance=bench.get("tol"))
        if result["status"] == "ran":
            result["oracle_ok"] = suite.verify((folder / "run.out").read_bytes(), expected.read_bytes(),
                                              comparator, bench.get("tol", 0))
        if (not result.get("oracle_ok") or (code and mode in ("c", "direct")
                and not (code.get("linked_ok") and code.get("direct_evidence_ok")))):
            row["problems"].append(str(folder.relative_to(dest)))
        return result

    serial = not peer["single_thread"]
    mode = "sbcl-serial" if serial else "sbcl"
    folder = dest / mode
    folder.mkdir()
    code = sbcl_build(lisp, folder, env, ["main", *suite.HOT[name][1].split()], peer["build"][0], serial)
    if not code["disassembly_ok"]:
        row["problems"].append("SBCL listing")
    row[mode] = replay(folder, lisp, mode, peer, code)
    for src in sorted(base.parent.glob(f"{base.stem}-*.ben")):
        folder = dest / src.stem
        folder.mkdir()
        port = row["variants"][src.stem] = dict(source=artifact(src), bytecode=bytecode(src, folder, env))
        if not port["bytecode"]["ok"]:
            row["problems"].append(f"{src.stem}/bytecode")
        for arm in ("vm", "c", "direct"):
            target = folder / arm
            target.mkdir()
            build = None if arm == "vm" else native(src, target, env, arm)
            result = port[arm] = replay(target, src, arm, bend, build)
            if result.get("stdout") and row[mode].get("stdout"):
                result["stdout_equals_sbcl"] = result["stdout"]["sha256"] == row[mode]["stdout"]["sha256"]
    if not row["variants"]:
        row["problems"].append("no variants")
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    out = parser.parse_args().out.resolve()
    out.mkdir(parents=True)
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = subprocess.check_output([VM, "-v"], cwd=ROOT, text=True).strip()
    if head[:9] not in version:
        raise ValueError("rebuild the current Bender revision")
    report = dict(revision=head, version=version, rows=[])
    for name in suite.MANIFEST["benchmarks"]:
        dest = out / name
        dest.mkdir()
        row = check(name, dest)
        report["rows"].append(row)
        write(out / "results.json", report)
        print(name, len(row["variants"]), row["problems"], flush=True)
    if any(r["problems"] for r in report["rows"]):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
