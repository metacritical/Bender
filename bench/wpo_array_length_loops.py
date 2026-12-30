"""AI-authored constants and linked AArch64 shape checks for array loops."""

import re

from wpo_pair_report import require


LEAVES = ("array-sum", "array-dot", "array-scaled-sum")
CFG_MARKER = "/* WPO mixed SSA length CFG */"
LOOP_MARKER = "/* WPO mixed SSA length loop */"
BRANCH = re.compile(
    r"^\s*([0-9a-f]+):\s+(b(?:\.[a-z]+)?|[ct]bn?z|bl)\s+"
    r"(?:[^,;\n]+,\s*){0,2}0x([0-9a-f]+)(?:\s|$)"
)


def checksum(n):
    return 200 * (n // 4) + (0, 34, 82, 126)[n % 4]


def check_markers(part, match):
    prefix = part[:match.start()] if match else ""
    return prefix.count(CFG_MARKER) == prefix.count(LOOP_MARKER) == 1


def check_linked(exe, caller, leaves, edges):
    for name, body in leaves.items():
        start = int(body["address"], 16)
        calls = [edge for edge in edges[caller] if edge[1:] == ("bl", start)]
        require(calls, f"{exe.name}: boxed batch does not call linked {name}")
        backedges = sum(start <= target < pc and (target - start) % 4 == 0 and op != "bl"
                        for pc, op, target in edges[body["symbol"]])
        require(backedges, f"{exe.name}: linked {name} has no backward branch")
        body["backedges"] = backedges
