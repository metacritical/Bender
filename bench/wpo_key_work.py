"""Count slice lifetimes and hash-table work in canonical K-nucleotide.

Only the diagnostic executable links an instrumented copy of the amalgamation.
AI-authored by OpenAI GPT-6.3 Astra.
The lifetime probe counts unreclaimed slices, including those outside a
collection's scope. Stored-key counters track slices ever inserted as keys,
even after their table dies. Request bytes include the header and terminator
before allocator rounding. Lifetime probe AI-authored by OpenAI GPT-6.2 Sol Fast.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

from benchmarksgame.game_fasta_reference import write_verified_stdin
from benchmarksgame.game_knucleotide_reference import WIDTHS
from wpo_spec_layout import GAME, ROOT, WPO


FIELDS = ("slices", "slice_bytes", "slice_request_bytes", "native_slices",
          "string_table_finds", "string_table_hits", "string_rehash_keys",
          "string_dictionary_buckets", "reused_stores", "pauses",
          "slice_key_insertions", "slice_keys_ever_stored", "slice_key_updates",
          "slice_key_distinct_updates", "slice_key_distinct_reused_stores", "string_key_replacements",
          "gc_cycles", "slice_request_overhead", "slices_reclaimed", "slice_request_bytes_reclaimed",
          "stored_slice_keys_reclaimed", "slices_remaining", "slice_request_bytes_remaining",
          "stored_slice_keys_remaining", "slices_high_water", "slice_request_bytes_high_water")

GC_KINDS = ("minor", "major", "fiber_minor", "process_minor")
CYCLE_FIELDS = ("cycle", "slices", "slice_request_bytes", "slice_keys_ever_stored",
                "slices_reclaimed", "slice_request_bytes_reclaimed", "stored_slice_keys_reclaimed",
                "slices_remaining", "slice_request_bytes_remaining", "stored_slice_keys_remaining")
BALANCES = (("slices", "slices_reclaimed", "slices_remaining"),
            ("slice_request_bytes", "slice_request_bytes_reclaimed", "slice_request_bytes_remaining"),
            ("slice_keys_ever_stored", "stored_slice_keys_reclaimed", "stored_slice_keys_remaining"))


def inject(text):
    def replace(old, new, *, count=1):
        nonlocal text
        if text.count(old) != count:
            raise ValueError(f"expected {count} copies of runtime anchor: {old}")
        text = text.replace(old, new)

    def instrument_put(function, insert_indent):
        start = text.index(function)
        body = text[start:text.index("\n}", start)]
        update = "if (NULL != bucket && !bender_checktype(bucket->key, BENDER_NIL)) {"
        insert = "bucket->key = key;"
        if body.count(update) != 1 or body.count(insert) != 1:
            raise ValueError(f"unexpected table put: {function}")
        prefix, rest = body.split(update)
        branch, end, suffix = rest.partition("\n        }")
        barrier = "bender_gc_barrier_table(t, value);"
        if not end or branch.count(barrier) != 1 or insert not in suffix:
            raise ValueError(f"unexpected table update: {function}")
        branch = branch.replace(barrier, barrier + "\n            key_work_update(key, key_before, bucket->key, 0);")
        suffix = suffix.replace(insert, f"{insert}\n{insert_indent}key_work_insert(key, bucket->key);")
        replace(body, prefix + update + "\n            Bender key_before = bucket->key;" + branch + end + suffix)

    anchor = "extern BENDER_THREAD_LOCAL BenderVM bender_vm;"
    support = (Path(__file__).parent / "wpo_key_lifetime.c").read_text()
    fields = "\n".join(f"    unsigned long long {field};" for field in FIELDS)
    arguments = ",\n            ".join(f"key_work.{field}" for field in FIELDS)
    report = f"""
static void report_key_work(void) {{
    fprintf(stderr, "key-work {' '.join(['%llu'] * len(FIELDS))}\\n",
            {arguments});
}}
"""
    replace(anchor, f"{anchor}\nstatic BENDER_THREAD_LOCAL struct {{\n{fields}\n}} key_work;\n"
            + support + report)
    replace("*out = bender_stringv(sl_bytes, sl_len);",
            "*out = key_work_slice(bender_stringv(sl_bytes, sl_len), 1);")
    replace("return bender_stringv(view.bytes + range.start, range.end - range.start);",
            "return key_work_slice(bender_stringv(view.bytes + range.start, range.end - range.start), 0);")

    # Whole-object release covers listed and promoted strings. Young pages
    # can also discard their complete extent without individual releases.
    release = """void bender_gc_release_on(BenderSlabState *ss, BenderGCObject *mem,
                                           BenderSlabPage *page) { BN_RETURN();"""
    replace(release, release + "\n    key_work_release((uintptr_t) mem);")
    reset = "static void bender_young_reset(BenderSlabState *ss, BenderSlabPage *p, size_t nslots) {"
    replace(reset, reset + """
    if (key_work_capacity) {
        size_t stride = bender_slab_classes[p->class_index];
        uintptr_t first = (uintptr_t) BENDER_SLAB_SLOTS(p);
        for (size_t i = 0; i < nslots; i++) key_work_release(first + i * stride);
    }""")
    for kind in GC_KINDS:
        tick = f"BENDER_GC_WORK_TICK(work_gc_{kind});"
        replace(tick, f'key_work_gc_begin("{kind}");\n    ' + tick)
    replace("bender_vm.gc_active--;", "key_work_gc_end();\n    bender_vm.gc_active--;", count=len(GC_KINDS))
    teardown = "BENDERGC_PRIVATE void bender_clear_memory_impl(int for_exit) {"
    replace(teardown, teardown + """
    if (!key_work_finished) {
        key_work_finish();
        report_key_work();
    }""")

    replace("return (BenderKV *) bender_dict_find(t->data, t->capacity, key);", """
     BenderKV *found = (BenderKV *) bender_dict_find(t->data, t->capacity, key);
     if (bender_checktype(key, BENDER_STRING)) {
        key_work.string_table_finds++;
        if (found && !bender_checktype(found->key, BENDER_NIL)) key_work.string_table_hits++;
    }
    return found;""")
    rehash = "BenderKV *newkv = bender_table_find(t, kv->key);"
    replace(rehash, rehash + "\nif (bender_checktype(kv->key, BENDER_STRING)) key_work.string_rehash_keys++;")
    # Count inspected buckets on both sides of a wrap, including tombstones.
    start = text.index("BENDER_HOT const BenderKV *bender_dict_find(")
    body = text[start:text.index("\n}", start)]
    bucket = "const BenderKV *kv = buckets + i;"
    if body.count(bucket) != 2:
        raise ValueError("unexpected dictionary walk")
    replace(body, body.replace(bucket, bucket + """
         if (bender_checktype(key, BENDER_STRING)) key_work.string_dictionary_buckets++;"""))

    # Compare the stored identity across the write itself, independently of
    # which route found the bucket. Rehashing is reported separately above.
    instrument_put("static int native_table_put_fast_impl(", "        ")
    instrument_put("BENDER_HOT void bender_table_put(", "            ")
    store = """void bender_native_table_kv_set(BenderTable *t, BenderKV *kv, Bender key, Bender value) {
    kv->value = value;
    bender_gc_barrier_table(t, key);
    bender_gc_barrier_table(t, value);
}"""
    updated = store.replace("    kv->value", "    Bender key_before = kv->key;\n    kv->value")
    replace(store, updated[:-1] + "    key_work_update(key, key_before, kv->key, 1);\n}")
    outer = "if (bender_gcs.depth > 0) return;"
    replace(outer, outer + "\n    key_work.pauses++;")
    return text


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def reference(path):
    lines = path.read_bytes().splitlines()
    headers = [line for line in lines if line.startswith(b">")]
    if len(headers) != 3 or not headers[-1].startswith(b">THREE "):
        raise ValueError("unexpected FASTA records")
    seq = b"".join(lines[lines.index(headers[-1]) + 1:]).upper()
    counts = [len(seq) - k + 1 for k in WIDTHS]
    distinct = sum(len({seq[i:i + k] for i in range(n)}) for k, n in zip(WIDTHS, counts))
    return {"slices": sum(counts) + len(headers),
            "slice_bytes": sum(k * n for k, n in zip(WIDTHS, counts)) + sum(map(len, headers)),
            "distinct_keys": distinct, "updates": sum(counts)}


def parse_probe(stderr):
    def counters(fields, values):
        values = list(map(int, values))
        if len(values) != len(fields) or any(value < 0 for value in values):
            raise ValueError("incomplete or invalid key-work counters")
        return dict(zip(fields, values))

    lines = stderr.decode(errors="replace").splitlines()
    summary, = [line.split()[1:] for line in lines if line.startswith("key-work ")]
    counts = counters(FIELDS, summary)
    cycles = []
    for line in lines:
        if line.startswith("key-work-gc "):
            _, kind, *values = line.split()
            cycle = counters(CYCLE_FIELDS, values)
            if kind not in GC_KINDS or cycle["cycle"] != len(cycles) + 1:
                raise ValueError(f"unexpected collection record: {line}")
            cycles.append(dict(kind=kind, **cycle))
    if len(cycles) != counts["gc_cycles"]:
        raise ValueError("incomplete collection history")
    return counts, cycles


def validate_lifetime(counts, cycles):
    # Allocated/ever-stored totals are cumulative; reclamation is per-cycle.
    for born, reclaimed, remaining in BALANCES:
        previous_births = total_reclaimed = 0
        for cycle in cycles:
            total_reclaimed += cycle[reclaimed]
            if (not previous_births <= cycle[born] <= counts[born]
                    or cycle[born] - total_reclaimed != cycle[remaining]):
                raise ValueError(f"slice balance failed for {born}: {cycle}")
            previous_births = cycle[born]
        if total_reclaimed != counts[reclaimed] or counts[born] - total_reclaimed != counts[remaining]:
            raise ValueError(f"final slice balance failed for {born}: {counts}")

    rows = [*cycles, counts]
    overhead = counts["slice_request_overhead"]
    for row in rows:
        if (row["stored_slice_keys_reclaimed"] > row["slices_reclaimed"]
                or row["stored_slice_keys_remaining"] > row["slices_remaining"]
                or row["slice_request_bytes_reclaimed"] < row["slices_reclaimed"] * overhead
                or row["slice_request_bytes_remaining"] < row["slices_remaining"] * overhead):
            raise ValueError(f"inconsistent slice reclamation: {row}")
    for born, _, remaining in BALANCES[:2]:
        high_water = counts[born + "_high_water"]
        if not max(row[remaining] for row in rows) <= high_water <= counts[born]:
            raise ValueError(f"inconsistent high-water count for {born}: {counts}")


def validate_counts(counts, cycles, ref, arm, n):
    distinct = ref["distinct_keys"]
    hits = ref["updates"] - distinct
    overhead = counts["slice_request_overhead"]
    if (any(counts[k] != ref[k] for k in ("slices", "slice_bytes"))
            or overhead <= 1
            or counts["slice_request_bytes"] != ref["slice_bytes"] + ref["slices"] * overhead
            or not 0 < counts["native_slices"] <= counts["slices"]
            or counts["string_table_finds"] < ref["updates"]):
        raise ValueError(f"{arm}/{n}: slice allocation or table lookups differ: {counts} vs {ref}")
    if (counts["slice_key_insertions"] != distinct or counts["slice_keys_ever_stored"] != distinct
            or counts["slice_key_updates"] != hits or counts["slice_key_distinct_updates"] != hits
            or bool(counts["reused_stores"]) != (arm == "reuse")
            or counts["reused_stores"] != counts["slice_key_distinct_reused_stores"]
            or counts["reused_stores"] > hits
            or counts["string_key_replacements"] != 0):
        raise ValueError(f"{arm}/{n}: stored key identity differs: {counts} vs {ref}")
    validate_lifetime(counts, cycles)
    if n == 400000 and (not counts["slices_reclaimed"] or not any(c["slices_remaining"] for c in cycles)):
        raise ValueError(f"{arm}/{n}: no observed slice reclamation or retention at GC")


def collect(out, objects):
    out.mkdir(parents=True)
    cli = ROOT / "build/bender"
    source = GAME / "k-nucleotide.ben"
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_NUM_THREADS="1", BENDER_JIT="off",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               XDG_CACHE_HOME=str(out / "cache"))
    version = subprocess.check_output([cli, "-v"], env=env, text=True).strip()
    result = {"version": version, "source": digest(source), "objects": [digest(p) for p in objects]}
    small, large = GAME / "expected/input.1000.fa", out / "input.fa"
    write_verified_stdin(large)
    inputs = [(1000, small, GAME / "expected/knucleotide.1000.out"),
              (400000, large, GAME / "expected/perf/k-nucleotide.400000.out")]
    result["inputs"] = {n: dict(reference(path), digest=digest(path)) for n, path, _ in inputs}
    for arm in ("ordinary", "reuse"):
        image = out / arm
        flags = {**WPO, "BENDER_WPO_SPEC": "1", "BENDER_WPO_PGO": "1",
                 "BENDER_WPO_TABLE_REUSE": str(int(arm == "reuse"))}
        command = [cli, "--aot", source, "--native", "--no-jit", "--no-auto-pgo",
                   *(arg for p in objects for arg in ("-x", p.resolve())), "-o", image]
        with (out / f"{arm}.log").open("xb") as log:
            subprocess.run(command, cwd=ROOT, env={**env, **flags}, stdout=log,
                           stderr=subprocess.STDOUT, check=True, timeout=240)
        native = out / f"{arm}-native/native.c"
        if ("if (bender_native_table_get_reuse(" in native.read_text()) != (arm == "reuse"):
            raise ValueError(f"wrong arm: {arm}")
        result[arm] = dict(binary=digest(image), native=digest(native), flags=flags)
        for n, path, expected in inputs:
            with path.open("rb") as stdin:
                run = subprocess.run([image], stdin=stdin, env=env, capture_output=True, timeout=180)
            (out / f"{arm}-{n}.log").write_bytes(run.stderr)
            (out / f"{arm}-{n}.out").write_bytes(run.stdout)
            run.check_returncode()
            if run.stdout != expected.read_bytes():
                raise ValueError(f"{arm}/{n}: output differs")
            counts, cycles = parse_probe(run.stderr)
            validate_counts(counts, cycles, result["inputs"][n], arm, n)
            print(arm, n, counts, flush=True)
            result[arm][n] = dict(counts, slice_gc_cycles=cycles)
    for n, _, _ in inputs:
        before, after = result["ordinary"][n], result["reuse"][n]
        if (before["string_table_finds"] - after["string_table_finds"] != after["reused_stores"]
                or before["string_table_hits"] - after["string_table_hits"] != after["reused_stores"]
                or before["string_rehash_keys"] != after["string_rehash_keys"]):
            raise ValueError(f"unexplained probe differences at {n}")
    (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inject", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("objects", type=Path, nargs="*")
    args = parser.parse_args()
    if args.inject:
        args.inject.write_text(inject((ROOT / "build/c/bender.c").read_text()))
    elif args.out and args.objects:
        collect(args.out.resolve(), args.objects)
    else:
        parser.error("use the test-wpo-key-work Make target with ARGS='--out NEW_DIRECTORY'")
