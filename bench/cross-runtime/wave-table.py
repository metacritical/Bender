"""AI-authored rendering of wave evidence; no timing or ranking across panels."""
import argparse
import csv
import json
from pathlib import Path
from statistics import median


def val(row, key):
    value = row.get(key)
    return "—" if value is None else f"{value:,.3f}"


def write_report(data, out):
    blocks = data["blocks"]
    medians = data["medians"]
    load = [r["before"]["load"][0] for b in blocks for r in b["rows"].values()]
    free = [r["before"]["free_percent"] for b in blocks for r in b["rows"].values()]
    swap = [r["before"]["swap"] for b in blocks for r in b["rows"].values()]
    attribution = bool(data.get("runtime_builds"))
    identity = ("AI-run revision and scheduler comparison." if attribution else
                f"AI-run against Bender `{data['revision'][:9]}`.")
    lines = [
        ("# Million-hop trampoline wave: revision and scheduler attribution" if attribution else
         "# Million-hop trampoline wave: fresh cross-runtime comparison"), "",
        f"{identity} {data['hops']:,} hops, "
        f"{len(blocks)} rotated sequential blocks, one fresh process per launch. "
        "Check-size runs are excluded. This is a local screen, not a quiet-host ranking.", "",
        f"Pre-launch one-minute load ranged **{min(load):.2f}–{max(load):.2f}**; "
        f"memory-pressure free indicator was **{min(free)}–{max(free)}%**. "
        f"First swap reading: `{swap[0]}`. Last: `{swap[-1]}`.", "",
        "| Runtime | Passed | Spawn ms | Handoff ms | In-process total ms | Process wall ms | Peak RSS MiB |",
        "|---|---:|---:|---:|---:|---:|---:|",
    ]
    for label, r in medians.items():
        cells = (label, f"{r['passes']}/{r['attempts']}", *(val(r, k) for k in
                 ("spawn_ms", "wave_ms", "total_ms", "wall_ms", "peak_rss_mib")))
        lines.append("| " + " | ".join(cells) + " |")
    lines += ["", "Each cell is a median of valid launches; phase medians need not sum.",
              "An exact output is required; failed or guarded launches remain in the CSV.",
              "Whole-process time includes startup and teardown. In-process time excludes both.",
              "This serial dependency chain compares scheduling and channel/mailbox choices,",
              "not parallel throughput or identical implementations.", "",
              "- Go uses `GOMAXPROCS=1`; Erlang uses `+S 1:1`."]
    if attribution:
        lines += ["- Bender uses the same unmodified fiber source with JIT hard-disabled.",
                  "- `runnext-off` sets `BENDER_SCHED_RUNNEXT=0`; `fairtick-off` sets `BENDER_SCHED_FAIRTICK=0`.",
                  "- `cooperative` sets `BENDER_TIMESLICE=0`. These diagnostics are not new defaults."]
    else:
        lines += ["- Rust uses current-thread Tokio; Python asyncio and lazy Ruby fibers can do initial work during handoff.",
                  "- Bender fibers are VM-local; actor rows use either one VM or 11 requested worker lanes."]
    if data.get("native_peer_versions"):
        lines += ["- Natalie compiles the Ruby fiber port. ClojureNative allocates continuations "
                  "and runs a trampoline; it does not model mailbox scheduling."]
    for name, reason in data.get("native_peer_skips", {}).items():
        lines.append(f"- `{name}`: {reason}")
    lines.append("")
    failed = [(b["order"].index(k) + 1, i, k, r.get("guard"), r.get("exit"))
              for i, b in enumerate(blocks, 1) for k, r in b["rows"].items() if not r["ok"]]
    for position, block, name, guard, exit_code in failed:
        lines.append(f"- Invalid: block {block}, position {position}, `{name}`: "
                     f"{guard or 'exit/output/RSS check failed'}, exit `{exit_code}`.")
    lines += ["", "## Build and JIT audit", "",
              "| Offline artifact | Build ms |", "|---|---:|"]
    for name, build in data["builds"].items():
        lines.append(f"| {name} | {val(build, 'offline_build_ms')} |")
    if data.get("game_wpo"):
        lines += ["", "## Game production defaults",
                  "", "`--production --backend c --shared-pgo --no-jit --no-incremental`.",
                  "No per-pass overrides. Each WPO image trained offline on the full input.",
                  "The 10,000-hop checks and one full-size warm-up per mode are excluded.",
                  "Ten rounds balance launch position and pair order.", "",
                  "| WPO image | Feedback accepted | Scalar selections | Native kernels |",
                  "|---|---:|---:|---:|"]
        for label, build in data["builds"].items():
            if build.get("shared_pgo"):
                lines.append(f"| {label} | yes | {build['scalar_budget'][2]} | {build['native_kernels']} |")
    if audit := data["audits"].get("fiber-auto"):
        lines += ["", f"The separate source-auto audit reported `{audit['jit_units']}` compiled units "
                  f"and `{audit['jit_entries']}` JIT entries. Its timing is not scored."]
    if data.get("instructions"):
        lines += ["", "## Same-block comparison", "",
                  "Each ratio is the median of per-block in-process totals divided by the current default.",
                  "Wins count only blocks in which both modes passed; the instruction count is from",
                  "one separately checked process, not one of the scored samples.", "",
                  "| Mode | Median ratio vs current default | Wins / matched | Retired instructions |",
                  "|---|---:|---:|---:|"]
        baseline = list(data["runtime_builds"])[-1] + "-default"
        for label, _ in medians.items():
            rows = [(b["rows"][label], b["rows"][baseline]) for b in blocks]
            ratios = [a["phase"]["total_ms"] / b["phase"]["total_ms"]
                      for a, b in rows if a["ok"] and b["ok"] and b["phase"]["total_ms"] > 0]
            ratio = f"{median(ratios):.3f}" if ratios else "—"
            insns = data["instructions"].get(label)
            lines.append(f"| {label} | {ratio} | {sum(x < 1 for x in ratios)}/{len(ratios)} | "
                         + (f"{insns:,}" if insns else "—") + " |")
    lines += ["", "See [reproduction and historical scope](../../cross-runtime/README.md).", ""]
    (out / "README.md").write_text("\n".join(lines))
    with (out / "milliseconds.csv").open("w", newline="") as file:
        csvout = csv.writer(file, lineterminator="\n")
        csvout.writerow(("block", "position", "runtime", "hops", "ok", "exit", "guard",
                         "spawn_ms", "wave_ms", "total_ms", "wall_ms", "peak_rss_bytes",
                         "load1_before", "free_percent_before", "swap_before"))
        for i, b in enumerate(blocks, 1):
            for position, name in enumerate(b["order"], 1):
                r = b["rows"][name]
                phase, before = r.get("phase") or {}, r["before"]
                csvout.writerow((i, position, name, r["n"], r["ok"], r.get("exit"),
                                 r.get("guard"), *(phase.get(k) for k in
                                 ("spawn_ms", "wave_ms", "total_ms")),
                                 f"{r['wall_s'] * 1000:.6f}" if "wall_s" in r else None,
                                 r.get("peak_rss_bytes"), before["load"][0],
                                 before["free_percent"], before["swap"]))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("receipt", type=Path)
    p.add_argument("out", type=Path)
    args = p.parse_args()
    args.out.mkdir(parents=True, exist_ok=False)
    write_report(json.loads(args.receipt.read_text()), args.out)
