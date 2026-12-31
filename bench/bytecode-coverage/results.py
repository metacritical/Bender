"""Join private benchmark evidence by catalog identity, never by basename.

Whole-workload agreement, agreement on a held-out common input, and running
different work with the same benchmark name are distinct outcomes.
AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path


def load(path):
    with path.open() as reader:
        return json.load(reader)


def standard_outcome(row):
    modes = row["modes"]
    if not all(modes.get(arm, {}).get("status") == "ran" for arm in ("vm", "c", "direct")):
        return "Bender mode unavailable or failed", None
    sbcl_key = "sbcl" if modes["sbcl"]["status"] == "ran" else "sbcl-serial"
    peer = modes.get(sbcl_key, {})
    if peer.get("status") != "ran":
        return "SBCL unavailable or failed", None
    if row["suite"] == "extended":
        if all(modes[arm].get("oracle_ok") is True for arm in ("vm", "c", "direct", sbcl_key)):
            return "workload outputs checked", sbcl_key
        return "output check incomplete", sbcl_key
    if not all(v.get("value_checks_ok") for v in modes.values()):
        return "output check incomplete", sbcl_key
    if peer.get("values_equal_vm") is True:
        return "workload outputs checked", sbcl_key
    if peer.get("shared_input_sort_ok") is True:
        return "shared-input kernel checked", sbcl_key
    if "work_difference" in row:
        return "both ran; outputs not comparable", sbcl_key
    return "output check incomplete", sbcl_key


def assemble(root):
    catalog = load(root / "catalog.json")
    standard = load(root / "standard/results.json")
    # A refreshed subset may supersede a completed capture. Use the merged
    # qualified report when present, never add both sets of rows together.
    import_report = Path("imported/qualified/report.json")
    if not (root / import_report).exists():
        import_report = Path("imported/report.json")
    imported = load(root / import_report)
    candidates = {}
    for row in standard["rows"]:
        status, peer = standard_outcome(row)
        candidates[row["suite"], row["workload"]] = dict(status=status, sbcl_mode=peer,
                evidence="standard/results.json", scope=row.get("work_difference", row.get("tolerance")),
                modes={k: v["status"] for k, v in row["modes"].items()})
    for row in imported["rows"]:
        key = row["suite"], row["workload"]
        if key in candidates:
            raise ValueError(f"ambiguous workload key: {key}")
        candidates[key] = dict(status={"matched": "workload outputs checked",
                                      "unpaired": "no paired run"}.get(row["status"], row["status"]),
                               evidence=str(import_report), reason=row.get("reason"),
                               scope=row.get("witness", row.get("scope")))
    shared_report = root / "common-inputs/results.json"
    if shared_report.is_file():
        shared = load(shared_report)
        for name, info in shared["rows"].items():
            passed = all(shared["modes"][arm]["samples"][key]["checks"].get(name) is True
                         for arm in ("vm", "c", "direct", "sbcl") for key in shared["inputs"])
            candidates["eight-row", name]["shared_input_variant"] = dict(
                passed=bool(shared["inputs"]) and passed, scope=info["adaptation"],
                evidence="common-inputs/results.json")
    observations = []
    for item in catalog["catalog_rows"]:
        identity = item["suite"], item["workload"]
        observations.append({**item, **candidates.pop(identity, {"status": "no evidence"})})
    if candidates:
        raise ValueError(f"observations outside catalog: {list(candidates)}")
    return {"catalog_revision": catalog["revision"], "rows": observations,
            "totals": dict(Counter(x["status"] for x in observations))}


def listing_index(root, result, dest):
    """Keep one row per workload even for shared files and generated ports.
    AI-authored by OpenAI GPT-6.3 Astra.
    """
    root = root.resolve()
    standard = {(r["suite"], r["workload"]): r for r in load(root / "standard/results.json")["rows"]}
    files = {}
    for path in {r["evidence"] for r in result["rows"] if r.get("evidence", "").startswith("imported/")}:
        files.update({(r["suite"], r["workload"]): r for r in load(root / path)["rows"]})

    def verify(path, digest=None):
        data = path.read_bytes()
        if not data or (digest and hashlib.sha256(data).hexdigest() != digest):
            raise ValueError(f"missing or stale listing: {path}")
        return str(path.resolve().relative_to(root))

    def artifact(record):
        return verify(Path(record["path"]), record["sha256"])

    records = []
    for r in result["rows"]:
        key = r["suite"], r["workload"]
        ben = sbcl = ""
        if key in standard:
            row = standard[key]
            if row.get("bytecode", {}).get("ok"):
                ben = artifact(row["bytecode"]["listing"])
            if r["sbcl_mode"]:
                sbcl = artifact(row["modes"][r["sbcl_mode"]]["code"]["disassembly"])
        elif key in files and files[key]["status"] == "matched":
            folder = Path(files[key]["evidence"])
            ben, sbcl = verify(folder / "bender.bytecode"), verify(folder / "sbcl.disasm")
        records.append((*key, r["status"], r.get("shared_input_variant", {}).get("passed", ""),
                        ben, sbcl, r.get("evidence"), r.get("reason")))
    with dest.open("w", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("suite", "workload", "comparison", "additional common input", "bytecode",
                         "SBCL listing", "run report", "reason"))
        writer.writerows(records)
    print(f"{sum(bool(r[4] and r[5]) for r in records)}/{len(records)} rows with paired listings")


def instruction_matrix(root, coverage_path, peers=None):
    coverage = load(coverage_path)
    bytecode_path = root / "bytecode/definitions.jsonl"
    peers = peers or root / "peers"
    if hashlib.sha256(bytecode_path.read_bytes()).hexdigest() != load(peers / "summary.json")["input_sha256"]:
        raise ValueError("peer comparison and bytecode corpus differ")
    matrix = {op: {"original_pcs": 0, "original_defs": 0, "bounded_peer_defs": 0,
                   "dispatch": coverage["named_witness"].get(op)}
              for op in sorted(coverage["dispatched"] + coverage["missing"])}
    with (peers / "peers.jsonl").open() as stream:
        results = {row["id"]: row for row in map(json.loads, stream)}
    with bytecode_path.open() as stream:
        for row in map(json.loads, stream):
            peer = results.pop(row["id"])
            if peer["source"] != row["source"]:
                raise ValueError(f"source mismatch: {row['id']}")
            counts = Counter(ins[0] for ins in row["instructions"])
            for op, n in counts.items():
                cell = matrix[op]
                cell["original_pcs"] += n
                cell["original_defs"] += 1
                if peer["status"] == "matched":
                    cell["bounded_peer_defs"] += 1
                    cell.setdefault("example_listing", {"definition": row["id"], "listing": peer["listing"]})
    if results:
        raise ValueError("unmatched peer comparison IDs")
    return matrix


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--coverage", type=Path, help="also join per-opcode counts to a dispatch coverage.json")
    parser.add_argument("--listings", type=Path, help="write a private TSV index of the original capture paths")
    parser.add_argument("--peers", type=Path, help="use a separate bounded replay for the same bytecode")
    args = parser.parse_args()
    if args.peers and not args.coverage:
        parser.error("--peers requires --coverage")
    result = assemble(args.evidence)
    if args.coverage:
        result["instruction_matrix"] = instruction_matrix(args.evidence, args.coverage, args.peers)
    if args.listings:
        listing_index(args.evidence, result, args.listings)
    args.out.write_text(json.dumps(result, indent=2) + "\n")
    print(result["totals"])
