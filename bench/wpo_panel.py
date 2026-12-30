"""AI-authored offline comparison of serial Native, WPO and C panel captures."""
import argparse
import csv
import json
from pathlib import Path
from statistics import geometric_mean

from bench_all import PASSES
from full_catalog import SUITES, game_name, inventory
from full_report import reduce_cell
from wpo_compare import read, timing


NATIVE = "bender-aot-native"
SECTIONS = {"micro": ["eight-row"], "panel": ["extended", "game"]}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_game(record, arm):
    # The canonical score always uses the original attempts, even when a
    # retry was faster or unflagged. Require five distinct original blocks.
    original = [r for r in record["runs"] if r["arm"] == game_name(arm)
                and r["pair"] >= 0 and r["attempt"] == 0]
    load = [r for r in record["pair_attempts"] if r["pair"] >= 0 and r["attempt"] == 0]
    for group in original, load:
        require(sorted(r["pair"] for r in group) == list(range(5)), "Game block coverage")
    require(all(type(r["flagged"]) is bool for r in load), "invalid load flag")
    require(all(r["status"] == 0 and r["stdout_sha256"] == record["oracle_sha256"]
                for r in original), "Game oracle mismatch")


def capture(folder, suites, enabled):
    config = json.loads((folder / "configuration.json").read_bytes())
    packet = json.loads((folder / "panel/results.json").read_bytes())
    game = json.loads((folder / "game/results.json").read_bytes()) if "game" in suites else {}
    raw = read(folder / "results.csv")
    arms = config["arms"]
    require(config["suites"] == suites and config["wpo"] is enabled
            and len(set(arms)) == len(arms) and NATIVE in arms and (enabled or "c" in arms)
            and config["requested_passes"] == (["BENDER_WPO_" + k for k in PASSES] if enabled else []),
            f"unexpected suite, arms or WPO passes: {folder}")
    require(config["jobs"] == packet["jobs"] == 1 and config["blocks"] == packet["blocks"] == 5
            and packet["smoke"] is False, f"expected five serial blocks: {folder}")
    entries = inventory([NATIVE] if enabled else [NATIVE, "c"], suites)
    require(set(raw) == {(s, w, a) for s in suites for w in SUITES[s] for a in arms},
            f"incomplete catalog: {folder}")
    for entry in entries:
        key = entry["suite"], entry["workload"], entry["arm"]
        row = raw[key]
        rebuilt = reduce_cell(entry, packet, game, {}, 5)
        require(row["jobs"] == "1" and row["port"] == str(entry["port"])
                and row["status"] == rebuilt["status"]
                and row["load_flagged_blocks"] == str(rebuilt.get("load_flagged_blocks", "")),
                f"status or load mismatch: {key}")
        value = timing(row)
        if value is None:
            require(not row["median_ms"] and not row["samples_ms"], f"unscored timing: {key}")
            continue
        require(value == float(row["median_ms"]) == rebuilt["median_ms"]
                and list(map(float, row["samples_ms"].split(";"))) == rebuilt["samples_ms"],
                f"sample mismatch: {key}")
        if key[0] == "game":
            check_game(game[key[1]], key[2])
    host = tuple(packet["host"][field] for field in ("platform", "machine", "cpu_count"))
    return host, raw, game


def compare(suite, case, native, wpo, c):
    result = {"suite": suite, "workload": case}
    for mode, row in (("native", native), ("wpo", wpo), ("c", c)):
        result[f"{mode}_status"] = row["status"]
        result[f"{mode}_ms"] = timing(row)
        result[f"{mode}_samples_ms"] = row["samples_ms"]
    for mode, row in (("native", native), ("wpo", wpo)):
        result[f"{mode}_load_flagged"] = row["load_flagged_blocks"]
    before, after, peer = (result[f"{mode}_ms"] for mode in ("native", "wpo", "c"))
    direction = "unscored"
    if before and after:
        direction = "faster" if after < before else "slower" if after > before else "tied"
    return dict(result, direction=direction, wpo_over_native=after / before if before and after else None,
                wpo_over_c=after / peer if after and peer else None)


def panel(root):
    rows = []
    hosts = set()
    for section, suites in SECTIONS.items():
        off_host, off, game_off = capture(root / (section + "-off"), suites, False)
        on_host, on, game_on = capture(root / (section + "-on"), suites, True)
        hosts.update([off_host, on_host])
        for suite in suites:
            for case in SUITES[suite]:
                if suite == "game" and case in game_on and case in game_off:
                    require(game_on[case]["oracle_sha256"] == game_off[case]["oracle_sha256"],
                            f"unequal Game oracles: {case}")
                rows.append(compare(suite, case, off[suite, case, NATIVE], on[suite, case, NATIVE],
                                    off[suite, case, "c"]))
    require(len(hosts) == 1, "host mismatch")
    return rows


def summary(rows):
    counts = {d: sum(r["direction"] == d for r in rows)
              for d in ("faster", "slower", "tied", "unscored")}
    for key in ("wpo_over_native", "wpo_over_c"):
        values = [row[key] for row in rows if row[key] is not None]
        counts[key] = {"matched": len(values), "geomean": geometric_mean(values) if values else None}
    return counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("csv", type=Path)
    args = parser.parse_args()
    data = panel(args.root)
    with args.csv.open("x", newline="") as out:
        writer = csv.DictWriter(out, fieldnames=list(data[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(data)
    for name in (*dict.fromkeys(r["suite"] for r in data), "all"):
        print(name, summary([r for r in data if name == "all" or r["suite"] == name]))
