"""Join the source peer map to measured listings. AI-authored by OpenAI GPT-6.2 Astra."""
import argparse
import csv
import json
from pathlib import Path
import re


def pc_locations(directory, case):
    owners = {symbol: fid for fid, item in case["bender"]["definitions"].items()
              for symbol in item["linked"]}
    labels = {}
    owner = None
    for num, line in enumerate((directory / "image-native/native.c").read_text().splitlines(), 1):
        # Match emitted definitions, including noinline attributes; prototypes
        # and unindented inner blocks do not start another function.
        header = re.match(r"^(?:static |double |void |int |NX_WPO_)[^;{]*?\b(\w+)\([^();{}]*\) \{$", line)
        if header:
            owner = header[1]
        label = re.match(r"^\s*(?:L|ls_pc_)(\d+):", line)
        if label and owner in owners:
            labels.setdefault((owners[owner], label[1]), []).append(f"{owner}:{num}")
    with (directory / "pc-map.tsv").open("w", newline="") as table:
        writer = csv.writer(table, delimiter="\t", lineterminator="\n")
        writer.writerow(("id", "name", "pc", "word", "source location", "instruction", "constant",
                         "jump destination", "explicit native.c labels (function:line)"))
        for row in (directory / "bytecode.tsv").read_text().splitlines():
            fields = row.split("\t", 6)
            fid, pc, ins = fields[0], fields[2], fields[5]
            args = ins.strip("()").split()
            target = int(pc) + int(args[-1]) if args[0].startswith("jmp") else ""
            if target != "" and not 0 <= target < case["bender"]["definitions"][fid]["pcs"]:
                raise ValueError(f"{directory}:{fid}:{pc}: jump outside function")
            writer.writerow([*fields, target, ", ".join(labels.get((fid, pc), []))])


def comparison(root):
    cases = json.loads((root / "index.json").read_text())["cases"]
    mapped = set()
    rows = []
    for line in Path(__file__).with_name("peers.tsv").read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            program = line.strip("[]")
            case = cases[program]
            pc_locations(root / program, case)
            definitions = {v["name"]: (i, v) for i, v in case["bender"]["definitions"].items()}
            continue
        name, c, lisp, note = line.split("\t")
        fid, item = definitions[name]
        if (program, fid) in mapped:
            raise ValueError(f"Repeated definition {program}:{fid}")
        mapped.add((program, fid))
        if c != "-" and not set(c.split(",")) <= set(case["c"]["symbols"]):
            raise ValueError(f"{program}:{name} missing C peer: {c}")
        arms = []
        for policy, peer in case["sbcl"].items():
            cl = lisp.split("/")[-1 if policy == "sbcl-best" else 0]
            if cl != "-" and not set(cl.split(",")) <= set(peer["functions"]):
                raise ValueError(f"{program}:{name} missing {policy} peer: {cl}")
            arms.append(f"{policy}: {cl}")
        ops = item["opcodes"]
        calls = [str(pc) for pc, op in enumerate(ops) if "call" in op]
        edges = [str(pc) for pc, op in enumerate(ops) if op.startswith("jmp")]
        rows.append((program, fid, name, f"0–{len(ops)-1}", item["descriptor_words_checked"],
                     ",".join(calls), ",".join(edges), ", ".join(item["linked"]) or "no separate symbol",
                     c, "; ".join(arms), note))
    count = sum(len(c["bender"]["definitions"]) for c in cases.values())
    if len(mapped) != count:
        raise ValueError(f"Peer map covers {len(mapped)}/{count} definitions")
    with (root / "functions.tsv").open("w", newline="") as table:
        writer = csv.writer(table, delimiter="\t", lineterminator="\n")
        writer.writerow(("program", "id", "function", "PCs", "descriptor verified", "bytecode calls",
                         "bytecode jumps", "linked Bender symbols", "linked C peer/caller",
                         "SBCL peer/caller", "comparison boundary"))
        writer.writerows(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", type=Path)
    comparison(parser.parse_args().corpus)
