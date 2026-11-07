#!/usr/bin/env python3
"""Per-step deltas of wave-stall-probe snapshots: wall time vs. time spent in
each collection kind (scoped proc/other, global minor, major, completion) on
the main VM (m_) and the workers (w_). Usage: analyze.py <arm>.stderr"""
import re, sys
KEYS = ["t_ms", "main_sm_ms", "main_smo_ms", "main_gminor_ms", "main_major_ms",
        "w_sm_ms", "w_smo_ms", "w_pc_ms", "w_gminor_ms", "w_major_ms", "w_cm_ms",
        "w_smo", "main_smo", "spawn_parked", "w_backlog", "w_sm_max_ms", "main_sm_max_ms"]
rows = []
for line in open(sys.argv[1]):
    if line.startswith("probe "):
        d = dict((k, float(v)) for k, v in re.findall(r"(\w+)=([-0-9.]+)", line))
        rows.append((line.split()[1], d))
prev = {k: 0.0 for k in KEYS}
print("step        dt_ms  m_smo_ms m_gmin m_maj  w_sm  w_smo_ms(n)  w_gmin w_maj  w_cm  gc_sum  other  parked backlog")
for tag, d in rows:
    dd = {k: d.get(k, 0) - prev.get(k, 0) for k in KEYS}
    gc = sum(dd[k] for k in ["main_sm_ms", "main_smo_ms", "main_gminor_ms", "main_major_ms"])
    wgc = sum(dd[k] for k in ["w_sm_ms", "w_smo_ms", "w_pc_ms", "w_gminor_ms", "w_major_ms", "w_cm_ms"])
    print(f"{tag:12s}{dd['t_ms']:7.0f} {dd['main_smo_ms']:8.1f} {dd['main_gminor_ms']:6.1f} {dd['main_major_ms']:5.1f} "
          f"{dd['w_sm_ms']:5.1f} {dd['w_smo_ms']:8.1f}({int(dd['w_smo'])}) {dd['w_gminor_ms']:6.1f} {dd['w_major_ms']:6.1f} "
          f"{dd['w_cm_ms']:5.1f} m={gc:6.1f} w={wgc:7.1f} {int(d.get('spawn_parked',0)):4d} {int(d.get('w_backlog',0)):6d}")
    prev = d
last = rows[-1][1]
print("totals:", {k: last.get(k) for k in ["main_smo", "main_smo_ms", "main_sm_max_ms", "w_smo", "w_smo_ms", "w_sm", "w_sm_ms", "w_sm_max_ms", "w_major_ms", "w_major_max_ms"]})
