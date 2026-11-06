#!/usr/bin/env python3
"""Aggregate rotated repetitions; failed trials never contribute timings."""
import json
from pathlib import Path
import re
import statistics

root = Path(__file__).resolve().parent
trials = [json.loads(line) for line in (root / "waves/trials.jsonl").read_text().splitlines()]
groups = {}
for trial in trials:
    match = re.fullmatch(r"(saved|default)-batch(\d+)-(original|fenced)-r(\d+)-n(\d+)",
                         trial["variant"])
    arm, batch, wave, rep, n = match.groups()
    key = (int(n), int(batch), wave, arm)
    groups.setdefault(key, []).append(trial)
aggregates = []
for (n, batch, wave, arm), rows in sorted(groups.items()):
    valid = [row for row in rows if row["ok"]]
    metrics = {}
    for metric in ("spawn_ms", "wave_ms", "submit_ms", "fence_ms", "ready_wave_ms", "total_ms"):
        values = [row["metrics"][metric] for row in valid if metric in row["metrics"]]
        if values:
            metrics[metric] = dict(samples=values, median=statistics.median(values),
                                   min=min(values), max=max(values))
    walls = [row["workload_s"] for row in valid]
    aggregates.append(dict(n=n, batch=batch, wave=wave, arm=arm,
                           passed=len(valid), attempted=len(rows), metrics=metrics,
                           wall_s_median=statistics.median(walls) if walls else None,
                           failures=[dict(variant=r["variant"], failures=r["failures"],
                                          exit=r["exit_status"], signal=r["term_signal"],
                                          timed_out=r["timed_out"], metrics=r["metrics"])
                                     for r in rows if not r["ok"]]))
(root / "wave-aggregate.json").write_text(json.dumps(aggregates, indent=2) + "\n")
lines = ["# Repeated wave results", "",
         "Milliseconds; medians of successful clean-exit runs only. Ranges are min–max.",
         "Pass counts disclose failures; a partial group is not a fully accepted timing result.",
         "Column medians are independent and may not sum. External wall includes shutdown.", "",
         "| N | batch | wave | build | pass | spawn/submit | fence | wave/post-fence | total [range] | wall s |",
         "|---:|---:|---|---|---:|---:|---:|---:|---:|---:|"]
for group in aggregates:
    metrics = group["metrics"]
    cells = []
    for names in (("spawn_ms", "submit_ms"), ("fence_ms",), ("wave_ms", "ready_wave_ms")):
        value = next((metrics[k]["median"] for k in names if k in metrics), None)
        cells.append(f"{value:.1f}" if value is not None else "—")
    total = metrics.get("total_ms")
    total_text = (f"{total['median']:.1f} [{total['min']:.1f}–{total['max']:.1f}]"
                  if total else "—")
    wall = group["wall_s_median"]
    wall_text = f"{wall:.3f}" if wall is not None else "—"
    lines.append(f"| {group['n']:,} | {group['batch']} | {group['wave']} | {group['arm']} | "
                 f"{group['passed']}/{group['attempted']} | {' | '.join(cells)} | {total_text} | {wall_text} |")
lines += ["", "All trial outcomes and raw samples are in `wave-aggregate.json` and `waves/trials.jsonl`.", ""]
(root / "wave-results.md").write_text("\n".join(lines))
print("\n".join(lines))
