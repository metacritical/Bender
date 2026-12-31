"""Join private benchmark evidence by catalog identity, never by basename.

Whole-workload agreement, agreement on a held-out common input, and running
different work with the same benchmark name are distinct outcomes.
AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
from collections import Counter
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


def instruction_matrix(root, coverage_path):
    coverage = load(coverage_path)
    bytecode_path = root / "bytecode/definitions.jsonl"
    peers = root / "peers"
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
    args = parser.parse_args()
    result = assemble(args.evidence)
    if args.coverage:
        result["instruction_matrix"] = instruction_matrix(args.evidence, args.coverage)
    args.out.write_text(json.dumps(result, indent=2) + "\n")
    print(result["totals"])
