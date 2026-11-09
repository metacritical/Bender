#!/usr/bin/env python3
"""Summarize trials.jsonl into markdown tables (summary.md).

Medians use only passing, non-noisy samples (a rerun of a noisy sample counts
as a normal sample). Every trial -- pass, fail, timeout, skip, noisy -- is
counted in the pass column so nothing is dropped.
"""

from __future__ import annotations

import json
import re
import pathlib
import statistics as st

HERE = pathlib.Path(__file__).resolve().parent
ORDER = ["bender-procs-l0", "bender-procs-l11", "bender-fibers", "go", "erlang",
         "python-asyncio", "python-gen", "ruby-fiber", "ruby-fiber-eager",
         "ruby-ractor", "ruby-thread"]


def fmt(vals: list[float]) -> str:
    if not vals:
        return "—"
    m = st.median(vals)
    return f"{m:.0f} ({min(vals):.0f}–{max(vals):.0f})" if len(vals) > 1 else f"{m:.0f}"


def main() -> None:
    rows = [json.loads(l) for l in (HERE / "trials.jsonl").read_text().splitlines() if l.strip()]
    rows = [r for r in rows if r.get("kind") != "meta"]
    noisy_replaced = {(r["rerun_of_n"], r["rerun_of_arm"], r["rerun_of_rep"])
                      for r in rows if r.get("rerun_of_arm")}
    sizes = sorted({r["n"] for r in rows})
    out = []
    for n in sizes:
        out.append(f"\n### N = {n:,}\n")
        out.append("| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |")
        out.append("|---|---:|---:|---:|---:|---:|---:|---|")
        for arm in ORDER:
            rs = [r for r in rows if r["n"] == n and r["arm"] == arm]
            if not rs:
                continue
            attempted = [r for r in rs if not r.get("skipped")]
            good = [r for r in attempted if r["ok"] and not r.get("noisy")]
            noisy = [r for r in attempted if r.get("noisy")]
            fails = [r for r in attempted if not r["ok"]]
            skips = [r for r in rs if r.get("skipped")]
            notes = []
            for r in fails:
                why = r.get("termination") or (f"exit {r['exit']}" if r["exit"] != 0 else "wrong result")
                if r["exit"] in (-11, 139):
                    why = "SIGSEGV"
                heads = [h for h in (x.strip() for x in r.get("stderr_head", []))
                         if h and "warning:" not in h and "time:" not in h
                         and not re.match(r"^\d", h)]
                if heads:
                    h = re.sub(r"^\S*/cross-runtime/", "", heads[0])
                    why += f": `{h[:70]}`"
                if r.get("termination") == "timeout":
                    log = (HERE / r["log_stderr"]).read_text(errors="replace")
                    m = re.search(r"([\d.]+) real\s+([\d.]+) user", log)
                    if m:
                        why += f" ({float(m[2]):.1f} s CPU in {float(m[1]):.0f} s wall"
                        if r.get("max_rss_bytes"):
                            why += f", {r['max_rss_bytes'] / 2**20:.0f} MiB RSS at kill"
                        why += ")"
                notes.append(why)
            if skips:
                notes.append(f"{len(skips)} skipped after timeout")
            if noisy:
                rep = sum(1 for r in noisy if (r["n"], r["arm"], r["rep"]) in noisy_replaced)
                notes.append(f"{len(noisy)} noisy excluded ({rep} rerun)")
            passes = sum(1 for r in attempted if r["ok"] and not r.get("rerun_of_arm"))
            reruns_ok = sum(1 for r in attempted if r["ok"] and r.get("rerun_of_arm"))
            total_trials = len([r for r in rs if not r.get("rerun_of_arm")])
            pc = f"{passes}/{total_trials}" + (f" (+{reruns_ok} rerun)" if reruns_ok else "")
            rss = [r["max_rss_bytes"] / 2**20 for r in good if r.get("max_rss_bytes")]
            out.append(
                f"| {arm} | {pc} | {fmt([r['spawn_ms'] for r in good])} | "
                f"{fmt([r['wave_ms'] for r in good])} | {fmt([r['total_ms'] for r in good])} | "
                f"{(f'{st.median([r['wall_s'] for r in good]):.2f}' if good else '—')} | "
                f"{(f'{st.median(rss):.0f}' if rss else '—')} | {'; '.join(dict.fromkeys(notes))} |")
    (HERE / "summary.md").write_text("\n".join(out).lstrip() + "\n")
    print("\n".join(out))


if __name__ == "__main__":
    main()
