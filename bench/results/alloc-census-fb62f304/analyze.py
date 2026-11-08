#!/usr/bin/env python3
"""Aggregate allocation-census dumps (tools/alloc-census-general.patch).

Usage: analyze.py RUNDIR BINARY OUTDIR

RUNDIR/<workload>/census.tsv.<pid> files are merged per workload. Sampled
site rows carry raw return addresses; they are symbolized against BINARY
with `nm -n`, using each file's anchor (runtime address of bender_gcalloc)
to remove the ASLR slide. Writes OUTDIR/summary.json, OUTDIR/summary.md and
OUTDIR/sites-<workload>.tsv (symbolized, scaled site table).
"""
import bisect, collections, glob, json, os, re, subprocess, sys

RUN, BIN, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(OUT, exist_ok=True)

OPS = """NOOP ERROR TYPECHECK RETURN RETURN_NIL ADD_IMMEDIATE ADD SUBTRACT_IMMEDIATE
SUBTRACT MULTIPLY_IMMEDIATE MULTIPLY DIVIDE_IMMEDIATE DIVIDE DIVIDE_FLOOR MODULO
REMAINDER BAND BOR BXOR BNOT SHIFT_LEFT SHIFT_LEFT_IMMEDIATE SHIFT_RIGHT
SHIFT_RIGHT_IMMEDIATE SHIFT_RIGHT_UNSIGNED SHIFT_RIGHT_UNSIGNED_IMMEDIATE
MOVE_FAR MOVE_NEAR JUMP JUMP_IF JUMP_IF_NOT JUMP_IF_NIL JUMP_IF_NOT_NIL
GREATER_THAN GREATER_THAN_IMMEDIATE LESS_THAN LESS_THAN_IMMEDIATE EQUALS
EQUALS_IMMEDIATE COMPARE LOAD_NIL LOAD_TRUE LOAD_FALSE LOAD_INTEGER
LOAD_CONSTANT LOAD_UPVALUE LOAD_SELF SET_UPVALUE CLOSURE PUSH PUSH_2 PUSH_3
PUSH_ARRAY CALL TAILCALL RESUME SIGNAL PROPAGATE IN GET PUT GET_INDEX
PUT_INDEX LENGTH MAKE_ARRAY MAKE_BUFFER MAKE_STRING MAKE_STRUCT MAKE_TABLE
MAKE_TUPLE MAKE_BRACKET_TUPLE GREATER_THAN_EQUAL LESS_THAN_EQUAL NEXT
NOT_EQUALS NOT_EQUALS_IMMEDIATE CANCEL IN_IMMEDIATE BAND_IMMEDIATE
BOR_IMMEDIATE BXOR_IMMEDIATE MAKE_SCRATCH_TUPLE""".split()
def opname(o):
    o = int(o)
    if o == 255: return "(none)"
    return OPS[o] if o < len(OPS) else "op%d" % o

# --- symbols -------------------------------------------------------------
syms = []
for line in subprocess.run(["nm", "-n", BIN], capture_output=True, text=True).stdout.splitlines():
    parts = line.split()
    if len(parts) == 3 and parts[1] in "tT":
        name = parts[2]
        if name.startswith("_"): name = name[1:]
        syms.append((int(parts[0], 16), name))
addrs = [a for a, _ in syms]
nm_anchor = dict((n, a) for a, n in syms)["bender_gcalloc"]
def sym(addr):
    i = bisect.bisect_right(addrs, addr) - 1
    if i < 0: return "?"
    n = syms[i][1]
    return re.sub(r"\.cold\.\d+$", "", n)

CENSUS = re.compile(r"^(bcen_\w+|bender_census_\w+)$")
# Allocator wrappers skipped when looking for the allocating "user" frame.
ALLOC_NAMES = set("""bender_gcalloc bender_tuple_begin bender_tuple_n bender_tuple_end bender_array
bender_array_n bender_array_weak bender_array_init bender_array_ensure bender_table bender_table_weakk
bender_table_weakv bender_table_weakkv bender_table_init bender_table_init_raw bender_table_rehash
bender_struct_begin bender_struct_end bender_string_begin bender_string bender_stringv bender_cstring
bender_string_end bender_symbol bender_csymbol bender_symbol_gen bender_keyword bender_ckeyword
bender_buffer bender_buffer_init bender_buffer_extra bender_buffer_ensure bender_buffer_setcount
bender_abstract bender_abstract_begin bender_abstract_threaded bender_abstract_begin_threaded
bender_abstract_end bender_funcdef_alloc fiber_alloc bender_fiber array_allocate bender_malloc
bender_realloc bender_calloc bender_free bender_smalloc bender_srealloc bender_scalloc
bender_memalloc_empty bender_formatc bender_formatbv""".split())
class _A:
    def match(self, x): return x in ALLOC_NAMES or CENSUS.match(x) is not None
ALLOC = _A()
ENTRY = re.compile(r"^(cfun_\w+|run_vm|bender_compile\w*|benderc_\w+|bender_unmarshal\w*|"
                   r"bender_marshal\w*|unmarshal_\w+|marshal_\w+|bender_parser\w*|bender_dobytes|"
                   r"bender_loop1|bender_ev_\w+|bender_proc_\w+|bender_lane_\w+|bender_fiber_\w+|"
                   r"bender_collect\w*|bender_sweep\w*)$")

NB = 10
def blank():
    return {"T": collections.Counter(), "TB": collections.Counter(),
            "O": collections.Counter(), "OB": collections.Counter(),
            "C": [0, 0], "P": collections.Counter(), "H": collections.Counter(),
            "sites": {}, "files": 0, "shift_mask": None}

def load(wl, path):
    d = W[wl]
    d["files"] += 1
    anchor = None
    slide = 0
    for line in open(path):
        f = line.rstrip("\n").split("\t")
        k = f[0]
        if k == "H":
            kv = dict(x.split("=", 1) for x in f[1:])
            anchor = int(kv["anchor_bender_gcalloc"], 16)
            slide = anchor - nm_anchor
            d["shift_mask"] = int(kv["sample_shift_mask"])
            for key in ("global_minors", "majors", "scoped", "site_overflow", "stale"):
                d["H"][key] += int(kv[key])
        elif k == "T":
            t = "abstract" if f[1] == "none" else f[1]
            d["T"][(t, int(f[2]))] += int(f[3]); d["TB"][(t, int(f[2]))] += int(f[4])
        elif k == "O":
            t = "abstract" if f[2] == "none" else f[2]
            d["O"][(opname(f[1]), t)] += int(f[3]); d["OB"][(opname(f[1]), t)] += int(f[4])
        elif k == "C":
            d["C"][0] += int(f[1]); d["C"][1] += int(f[2])
        elif k == "P":
            for x in f[1:]:
                a, b = x.split("="); d["P"][a] += int(b)
        elif k == "S":
            kind = int(f[2]); typ = "abstract" if f[3] == "none" else f[3]
            op = opname(f[4]); comp = int(f[5]); n = int(f[6]); b = int(f[7])
            life = [int(x) for x in f[8:8 + NB]]
            lifeb = [int(x) for x in f[8 + NB:8 + 2 * NB]]
            frames = [sym(int(x, 16) - slide - 1) for x in f[8 + 2 * NB].split(",") if x]
            frames = [x for x in frames if not CENSUS.match(x)]
            user = next((x for x in frames if not ALLOC.match(x)), "?")
            entry = next((x for x in frames if ENTRY.match(x)), "?")
            f0 = frames[0] if frames else "?"
            key = (kind, typ, op, comp, f0, user, entry, " < ".join(frames[:5]))
            s = d["sites"].setdefault(key, {"n": 0, "b": 0, "life": [0] * NB, "lifeb": [0] * NB})
            s["n"] += n; s["b"] += b
            for i in range(NB):
                s["life"][i] += life[i]; s["lifeb"][i] += lifeb[i]

W = collections.defaultdict(blank)
for wd in sorted(glob.glob(os.path.join(RUN, "*"))):
    if not os.path.isdir(wd): continue
    for p in sorted(glob.glob(os.path.join(wd, "census.tsv.*"))):
        load(os.path.basename(wd), p)

BUCKETS = ["young", "surv1", "old", "major", "expl0", "expl1", "realloc", "live", "scoped0", "scoped1"]
summary = {}
md = []
for wl, d in W.items():
    scale = (d["shift_mask"] or 0) + 1
    tot_n = sum(d["T"].values()); tot_b = sum(d["TB"].values())
    by_type = collections.Counter(); by_type_b = collections.Counter()
    for (t, c), v in d["T"].items(): by_type[t] += v
    for (t, c), v in d["TB"].items(): by_type_b[t] += v
    by_class = collections.Counter()
    for (t, c), v in d["T"].items(): by_class[c] += v
    gc_sites = {k: v for k, v in d["sites"].items() if k[0] == 0}
    pl_sites = {k: v for k, v in d["sites"].items() if k[0] == 1}
    def life_tot(sites, field="life"):
        L = [0] * NB
        for v in sites.values():
            for i in range(NB): L[i] += v[field][i]
        return L
    L = life_tot(gc_sites); LB = life_tot(gc_sites, "lifeb")
    settled = sum(L) or 1; settledb = sum(LB) or 1
    short = L[0] + L[4] + L[8]; shortb = LB[0] + LB[4] + LB[8]
    # G3a: constructor-opcode tuples/structs allocated directly by run_vm.
    g3_ops = {"MAKE_TUPLE", "MAKE_BRACKET_TUPLE", "MAKE_STRUCT"}
    g3_n = sum(v for (op, t), v in d["O"].items() if op in g3_ops and t in ("tuple", "struct"))
    g3_b = sum(v for (op, t), v in d["OB"].items() if op in g3_ops and t in ("tuple", "struct"))
    g3_sites = {k: v for k, v in gc_sites.items() if k[2] in g3_ops and k[5] == "run_vm"}
    g3L = life_tot(g3_sites); g3s = sum(g3L) or 1
    g3_short = (g3L[0] + g3L[4] + g3L[8]) / g3s
    # vararg rest tuples / structs (call-time packing)
    rest_sites = {k: v for k, v in gc_sites.items() if k[5] in ("bender_fiber_funcframe", "bender_fiber_funcframe_tail")}
    rest_n = sum(v["n"] for v in rest_sites.values()) * scale
    restL = life_tot(rest_sites); rests = sum(restL) or 1
    # closures (CLOSURE op: function + lazily captured funcenv)
    clo_n = sum(v for (op, t), v in d["O"].items() if op == "CLOSURE" and t in ("function", "funcenv"))
    clo_b = sum(v for (op, t), v in d["OB"].items() if op == "CLOSURE" and t in ("function", "funcenv"))
    # G0: GC objects allocated by C code (not the VM's own constructor ops,
    # not the compiler) that die before surviving a global collection.
    g0_sites = {k: v for k, v in gc_sites.items() if k[5] != "run_vm" and k[3] == 0}
    g0L = life_tot(g0_sites); g0LB = life_tot(g0_sites, "lifeb")
    g0_short_n = (g0L[0] + g0L[4] + g0L[8]) * scale
    g0_short_b = (g0LB[0] + g0LB[4] + g0LB[8]) * scale
    g0_by_entry = collections.Counter(); g0_by_entry_b = collections.Counter()
    for k, v in g0_sites.items():
        sh = v["life"][0] + v["life"][4] + v["life"][8]
        g0_by_entry[k[6] if k[6] != "?" else k[5]] += sh * scale
        g0_by_entry_b[k[6] if k[6] != "?" else k[5]] += (v["lifeb"][0] + v["lifeb"][4] + v["lifeb"][8]) * scale
    # G0 concrete: GC buffers used only as scratch by C string builders.
    TEMP_BUF = {"bender_core_string", "bender_core_symbol", "bender_core_keyword",
                "bender_core_describe", "cfun_string_format", "bender_core_expand_path"}
    tb_sites = {k: v for k, v in gc_sites.items() if k[1] == "buffer" and k[5] in TEMP_BUF}
    tb_n = sum(v["n"] for v in tb_sites.values()) * scale
    tb_b = sum(v["b"] for v in tb_sites.values()) * scale
    # Constructor-opcode arrays (mutable: G3a extension, bounded capacity)
    arr_n = d["O"].get(("MAKE_ARRAY", "array"), 0); arr_b = d["OB"].get(("MAKE_ARRAY", "array"), 0)
    arr_sites = {k: v for k, v in gc_sites.items() if k[2] == "MAKE_ARRAY" and k[1] == "array" and k[5] == "run_vm"}
    arrL = life_tot(arr_sites); arrs = sum(arrL) or 1
    # `tuple` core function (non-opcode tuple construction)
    ctup_n = sum(v["n"] for k, v in gc_sites.items() if k[1] == "tuple" and k[5] == "bender_core_tuple") * scale
    # payload traffic
    P = d["P"]
    pl_L = life_tot(pl_sites); pl_LB = life_tot(pl_sites, "lifeb")
    pl_by = collections.Counter(); pl_by_b = collections.Counter(); pl_tr = collections.Counter()
    for k, v in pl_sites.items():
        pl_by[k[4]] += v["n"] * scale; pl_by_b[k[4]] += v["b"] * scale
        pl_tr[k[4]] += v["life"][4] * scale
    large_n = sum(v for (t, c), v in d["T"].items() if c == 8)
    large_b = sum(v for (t, c), v in d["TB"].items() if c == 8)
    top_gc = sorted(gc_sites.items(), key=lambda kv: -kv[1]["n"])[:25]
    S = {
        "files": d["files"], "sample_1_in": scale, "collections": dict(d["H"]),
        "gc_allocs": tot_n, "gc_bytes": tot_b,
        "by_type": by_type.most_common(), "by_type_bytes": by_type_b.most_common(),
        "by_class": sorted(by_class.items()),
        "top_ops": sorted(((f"{op}/{t}", v) for (op, t), v in d["O"].items()), key=lambda x: -x[1])[:15],
        "compiling_allocs": d["C"],
        "lifetime_counts_pct": {BUCKETS[i]: round(100.0 * L[i] / settled, 2) for i in range(NB)},
        "lifetime_bytes_pct": {BUCKETS[i]: round(100.0 * LB[i] / settledb, 2) for i in range(NB)},
        "short_lived_pct": round(100.0 * short / settled, 2),
        "short_lived_bytes_pct": round(100.0 * shortb / settledb, 2),
        "g3a_ctor_allocs": g3_n, "g3a_ctor_bytes": g3_b,
        "g3a_ctor_pct_allocs": round(100.0 * g3_n / (tot_n or 1), 2),
        "g3a_ctor_pct_bytes": round(100.0 * g3_b / (tot_b or 1), 2),
        "g3a_ctor_short_lived_pct": round(100.0 * g3_short, 2),
        "rest_tuple_allocs_est": rest_n, "rest_pct_allocs": round(100.0 * rest_n / (tot_n or 1), 2),
        "rest_short_lived_pct": round(100.0 * (restL[0] + restL[4] + restL[8]) / rests, 2),
        "closure_allocs": clo_n, "closure_bytes": clo_b,
        "closure_pct_allocs": round(100.0 * clo_n / (tot_n or 1), 2),
        "g0_c_short_allocs_est": g0_short_n, "g0_c_short_bytes_est": g0_short_b,
        "g0_c_short_pct_allocs": round(100.0 * g0_short_n / (tot_n or 1), 2),
        "g0_c_short_pct_bytes": round(100.0 * g0_short_b / (tot_b or 1), 2),
        "g0_top_entries": g0_by_entry.most_common(12),
        "payload": dict(P),
        "payload_lifetime_counts_pct": {BUCKETS[i]: round(100.0 * pl_L[i] / (sum(pl_L) or 1), 2) for i in range(NB)},
        "payload_lifetime_bytes_pct": {BUCKETS[i]: round(100.0 * pl_LB[i] / (sum(pl_LB) or 1), 2) for i in range(NB)},
        "payload_top_sites": pl_by.most_common(12),
        "payload_top_sites_bytes": pl_by_b.most_common(12),
        "payload_transient_top": pl_tr.most_common(10),
        "g0_temp_buffers_est": tb_n, "g0_temp_buffers_pct_allocs": round(100.0 * tb_n / (tot_n or 1), 2),
        "g0_temp_buffers_pct_bytes": round(100.0 * tb_b / (tot_b or 1), 2),
        "make_array_allocs": arr_n, "make_array_pct_allocs": round(100.0 * arr_n / (tot_n or 1), 2),
        "make_array_pct_bytes": round(100.0 * arr_b / (tot_b or 1), 2),
        "make_array_short_lived_pct": round(100.0 * (arrL[0] + arrL[4] + arrL[8]) / arrs, 2),
        "core_tuple_fn_allocs_est": ctup_n, "core_tuple_fn_pct_allocs": round(100.0 * ctup_n / (tot_n or 1), 2),
        "gc_large_allocs": large_n, "gc_large_bytes": large_b,
        "top_gc_sites": [{"type": k[1], "op": k[2], "compiling": k[3], "user": k[5], "entry": k[6],
                          "n_est": v["n"] * scale, "short_pct": round(100.0 * (v["life"][0] + v["life"][4] + v["life"][8]) / (sum(v["life"]) or 1), 1),
                          "live_pct": round(100.0 * v["life"][7] / (sum(v["life"]) or 1), 1),
                          "path": k[7]} for k, v in top_gc],
    }
    summary[wl] = S
    with open(os.path.join(OUT, f"sites-{wl}.tsv"), "w") as fh:
        fh.write("kind\ttype\top\tcompiling\tf0\tuser\tentry\tn_est\tbytes_est\t" + "\t".join(BUCKETS) + "\tpath\n")
        for k, v in sorted(d["sites"].items(), key=lambda kv: -kv[1]["n"]):
            fh.write("\t".join([("payload" if k[0] else "gc"), k[1], k[2], str(k[3]), k[4], k[5], k[6],
                                str(v["n"] * scale), str(v["b"] * scale)] + [str(x) for x in v["life"]] + [k[7]]) + "\n")

json.dump(summary, open(os.path.join(OUT, "summary.json"), "w"), indent=1)

def fmt(n):
    return f"{n/1e6:.2f}M" if n >= 1e6 else (f"{n/1e3:.1f}K" if n >= 1e3 else str(n))
for wl, S in summary.items():
    md.append(f"### {wl}\n")
    md.append(f"- GC allocations {fmt(S['gc_allocs'])} ({fmt(S['gc_bytes'])}B requested); "
              f"payload malloc {fmt(S['payload'].get('malloc', 0))} / calloc {fmt(S['payload'].get('calloc', 0))} / "
              f"realloc {fmt(S['payload'].get('realloc', 0))} calls, "
              f"{fmt(S['payload'].get('malloc_b', 0) + S['payload'].get('calloc_b', 0) + S['payload'].get('realloc_b', 0))}B; "
              f"collections {S['collections']}")
    md.append("- top types: " + ", ".join(f"{t} {100.0*v/(S['gc_allocs'] or 1):.1f}%" for t, v in S["by_type"][:6]))
    md.append("- top op/type: " + ", ".join(f"{k} {100.0*v/(S['gc_allocs'] or 1):.1f}%" for k, v in S["top_ops"][:6]))
    md.append(f"- short-lived (freed before surviving a global collection): {S['short_lived_pct']}% of sampled objects, "
              f"{S['short_lived_bytes_pct']}% of bytes; live at exit/teardown {S['lifetime_counts_pct']['live']}%; "
              f"survived a major {S['lifetime_counts_pct']['major']}%")
    md.append(f"- G3a ctor tuples/structs: {S['g3a_ctor_pct_allocs']}% of allocs, {S['g3a_ctor_pct_bytes']}% of bytes, "
              f"{S['g3a_ctor_short_lived_pct']}% of them short-lived; vararg rest packing {S['rest_pct_allocs']}% "
              f"({S['rest_short_lived_pct']}% short); closures (fn+env) {S['closure_pct_allocs']}%")
    md.append(f"- G0 concrete temp GC buffers (string/symbol/describe/format builders): {S['g0_temp_buffers_pct_allocs']}% of allocs, "
              f"{S['g0_temp_buffers_pct_bytes']}% of bytes; MAKE_ARRAY arrays {S['make_array_pct_allocs']}% of allocs "
              f"({S['make_array_short_lived_pct']}% short); `tuple` fn {S['core_tuple_fn_pct_allocs']}%")
    md.append(f"- G0 upper bound (C-allocated, short-lived, not compiling): {S['g0_c_short_pct_allocs']}% of allocs, "
              f"{S['g0_c_short_pct_bytes']}% of bytes; top entries: "
              + ", ".join(f"{e} {fmt(n)}" for e, n in S["g0_top_entries"][:6]))
    md.append(f"- payload lifetime (sampled): transient C free {S['payload_lifetime_counts_pct']['expl0']}%, "
              f"ended by realloc {S['payload_lifetime_counts_pct']['realloc']}%, freed with owner "
              f"{round(S['payload_lifetime_counts_pct']['young'] + S['payload_lifetime_counts_pct']['surv1'] + S['payload_lifetime_counts_pct']['old'] + S['payload_lifetime_counts_pct']['major'], 2)}%; "
              f"top payload sites: " + ", ".join(f"{e} {fmt(n)}" for e, n in S["payload_top_sites"][:6]))
    md.append(f"- GC large (>512 B, malloc path): {fmt(S['gc_large_allocs'])} allocs, {fmt(S['gc_large_bytes'])}B\n")
open(os.path.join(OUT, "summary.md"), "w").write("\n".join(md) + "\n")
print("\n".join(md))
