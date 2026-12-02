"""AI-authored unslid address and linked-code comparison for a macOS suite pair."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

SYMBOLS = ("_nx_23", "_cfun_string_format", "_bender_buffer_format", "_bender_core_scannumber",
           "_bender_scan_number_base", "_cfun_buffer_chars", "_run_vm")


def inspect(path):
    image = path.read_bytes()
    load = subprocess.check_output(["otool", "-l", path], text=True)
    sections = {}
    for name, seg, addr, size, offset in re.findall(
            r"\bsectname (\S+)\s+segname (\S+)\s+addr (0x\w+)\s+size (0x\w+)\s+offset (\d+)", load):
        sections[f"{seg},{name}"] = dict(address=int(addr, 16), size=int(size, 16), file_offset=int(offset))
    symbols = [(int(a, 16), n) for a, n in re.findall(r"^([0-9a-f]+) [A-Za-z] (\S+)$",
               subprocess.check_output(["nm", "-n", path], text=True), re.M)]
    spans = {}
    inventory = {}
    for i, (a, n) in enumerate(symbols):
        if n not in SYMBOLS:
            continue
        sec, = [s for s in sections.values() if s["address"] <= a < s["address"] + s["size"]]
        end = min(next(b for b, _ in symbols[i + 1:] if b > a), sec["address"] + sec["size"])
        off = a - sec["address"] + sec["file_offset"]
        spans[n] = image[off:off + end - a]
        inventory[n] = dict(address=hex(a), mod64=a % 64, span=end - a,
                            sha256=hashlib.sha256(spans[n]).hexdigest())
    assert set(inventory) == set(SYMBOLS)
    return dict(sha256=hashlib.sha256(image).hexdigest(), symbols=inventory, sections=sections), spans


def compare(root):
    results = {}
    bodies = []
    for name in ("previous", "candidate"):
        results[name], spans = inspect(root / name)
        bodies.append(spans)
    return dict(images=results, comparison={
        n: {"address_delta": int(results["candidate"]["symbols"][n]["address"], 16)
                             - int(results["previous"]["symbols"][n]["address"], 16),
            "identical_linked_span": bodies[0][n] == bodies[1][n],
            "mismatched_words": sum(a != b for a, b in zip(
                (bodies[0][n][i:i+4] for i in range(0, len(bodies[0][n]), 4)),
                (bodies[1][n][i:i+4] for i in range(0, len(bodies[1][n]), 4))))
            if len(bodies[0][n]) == len(bodies[1][n]) else None} for n in SYMBOLS})


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("suite_folder", type=Path, help="followup directory with previous and candidate")
    print(json.dumps(compare(p.parse_args().suite_folder.resolve()), indent=2))
