"""Discover benchmark sources and workload rows independently of codegen success.

AI-authored by OpenAI GPT-6.2 Astra. The output is a local evidence artifact.
"""
import argparse
from collections import defaultdict
import importlib
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
BENCH = ROOT / "bench"
sys.path.insert(0, str(BENCH))
import full_catalog


def tracked():
    raw = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT)
    return set(raw.decode().rstrip("\0").split("\0"))


def find_sources(files):
    found = defaultdict(set)
    sources = sorted(p for p in files if p.endswith(".ben"))
    for p in sources:
        if p.startswith("bench/bytecode-coverage/"):
            continue  # audit tools and supplemental workloads are measured separately
        if p.startswith("bench/results/"):
            found[p].add("archived benchmark source")
        elif p.startswith(("bench/", "study/", "tools/hashbench/")):
            found[p].add("benchmark tree (includes drivers and source fragments)")
        elif p.startswith("test/") and "bench" in Path(p).stem:
            found[p].add("named benchmark under test/")
    # Some benchmark targets borrow fixtures from outside bench/. Resolve both
    # literal paths and unique leaf names used in path-join expressions.
    names = defaultdict(list)
    for p in sources:
        names[Path(p).name].append(p)
    drivers = sorted(p for p in files if p.startswith(("bench/", "study/"))
                     and p.endswith((".py", ".sh")) and not Path(p).name.startswith("test")
                     and not p.startswith("bench/bytecode-coverage/"))
    for driver in drivers:
        text = (ROOT / driver).read_text(errors="replace")
        for name in re.findall(r"""[\w./-]+\.ben\b""", text):
            choices = [name, str(Path(driver).parent / name)]
            if Path(name).name == name and len(names[name]) == 1:
                choices.extend(names[name])
            for match in choices:
                if match in files and not match.startswith("bench/bytecode-coverage/"):
                    found[match].add(driver)
                    break
    return found


def catalog():
    files = tracked()
    found = find_sources(files)
    matrix = full_catalog.inventory(["bender-aot-native", "sbcl"], full_catalog.SUITES)
    ports = {(entry["suite"], entry["workload"], entry["arm"]): entry["port"] for entry in matrix}
    rows = []
    for suite, cases in full_catalog.SUITES.items():
        for case in cases:
            if suite == "eight-row":
                source = BENCH / "micro/upstream/bender/perf.ben"
            elif suite == "extended":
                entry = next((e for e in full_catalog.EXT_ENTRIES if
                              e["benchmark"] == case and e["lang"] == "bender"), None)
                source = (BENCH / "micro/extended" / entry["src_dir"] / entry["files"][0]
                          if entry else None)
            elif suite == "game":
                source = BENCH / "benchmarksgame" / (case + ".ben")
            elif suite == "ruby-native":
                source = BENCH / "micro/ruby-native" / ("hello.ben" if case == "hello" else "work.ben")
            else:
                adapter = importlib.import_module(f"{suite}.suite")
                source = adapter.port_path(case, "bender-aot-native")
            relative = source.relative_to(ROOT).as_posix() if source else None
            rows.append(dict(suite=suite, workload=case, source=relative,
                             catalog_bender=ports[suite, case, "bender-aot-native"],
                             catalog_sbcl=ports[suite, case, "sbcl"]))
            if relative:
                found[relative].add(f"{suite}/{case}")
    targets = {}
    for makefile in ("Makefile", "tools/wpo/targets.mk", "bench/bytecode-coverage/targets.mk"):
        for name in re.findall(r"^(bench(?:-[\w-]+)?):", (ROOT / makefile).read_text(), re.M):
            if name != "bench-bytecode-coverage":
                targets[name] = makefile
    # A source mentioned by a runner may be the compiler or a regression
    # suite. Preserve the link without claiming it as a benchmark input.
    roots = ("bench/", "study/", "tools/hashbench/", "examples/desktop-jit/", "test/fixtures/")
    sources = sorted(p for p in found if p.startswith(roots) or "named benchmark under test/" in found[p])
    return dict(revision=subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
                catalog_rows=rows, sources=sources, other_references=sorted(found.keys() - set(sources)),
                provenance={p: sorted(reasons) for p, reasons in sorted(found.items())},
                make_targets=targets)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    data = catalog()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(data, indent=2) + "\n")
    print(f'{len(data["catalog_rows"])} catalog rows; {len(data["sources"])} Bender source files '
          f'and {len(data["make_targets"])} benchmark Make targets discovered')
