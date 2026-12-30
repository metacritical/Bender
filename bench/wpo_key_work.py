"""Count slice, hash-table and collection work in canonical K-nucleotide.

Only the diagnostic executable links an instrumented copy of the amalgamation.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

from benchmarksgame.game_fasta_reference import write_verified_stdin
from wpo_spec_layout import GAME, ROOT, WPO


FIELDS = ("slices", "slice_bytes", "slice_request_bytes", "native_slices",
          "string_table_finds", "string_table_hits", "string_rehash_keys",
          "string_dictionary_buckets", "reused_stores", "pauses", "pause_ns")


def inject(text):
    def replace(old, new):
        nonlocal text
        if text.count(old) != 1:
            raise ValueError(f"expected a unique runtime anchor: {old}")
        text = text.replace(old, new)

    anchor = "extern BENDER_THREAD_LOCAL BenderVM bender_vm;"
    replace(anchor, anchor + "\nstatic BENDER_THREAD_LOCAL struct { unsigned long long "
            + ", ".join(FIELDS) + "; } key_work;\n")
    for statement, size, native in (
        ("*out = bender_stringv(sl_bytes, sl_len);", "sl_len", True),
        ("return bender_stringv(view.bytes + range.start, range.end - range.start);",
         "range.end - range.start", False),
    ):
        replace(statement, f"""key_work.slices++;
        key_work.slice_bytes += ({size});
        key_work.slice_request_bytes += sizeof(BenderStringHead) + (size_t)({size}) + 1;
        {"key_work.native_slices++;" if native else ""}
        {statement}""")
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
    store = "void bender_native_table_kv_set(BenderTable *t, BenderKV *kv, Bender key, Bender value) {"
    replace(store, store + "\nif (bender_checktype(key, BENDER_STRING)) key_work.reused_stores++;")
    outer = "if (bender_gcs.depth > 0) return;"
    replace(outer, outer + "\nkey_work.pauses++; key_work.pause_ns += ns;")
    return text + """
#include <stdio.h>
static void __attribute__((destructor)) report_key_work(void) {
    fprintf(stderr, "key-work """ + " ".join(["%llu"] * len(FIELDS)) + r"""\n",
            """ + ", ".join("key_work." + field for field in FIELDS) + """);
}
"""


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def reference(path):
    lines = path.read_bytes().splitlines()
    headers = [line for line in lines if line.startswith(b">")]
    if len(headers) != 3 or not headers[-1].startswith(b">THREE "):
        raise ValueError("unexpected FASTA records")
    seq = b"".join(lines[lines.index(headers[-1]) + 1:]).upper()
    lengths = [1, 2, 3, 4, 6, 12, 18]
    counts = [len(seq) - k + 1 for k in lengths]
    return {"slices": sum(counts) + len(headers),
            "slice_bytes": sum(k * n for k, n in zip(lengths, counts)) + sum(map(len, headers)),
            "updates": sum(counts)}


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
            line, = [s for s in run.stderr.splitlines() if s.startswith(b"key-work ")]
            values = list(map(int, line.split()[1:]))
            if len(values) != len(FIELDS):
                raise ValueError("incomplete probe")
            counts = dict(zip(FIELDS, values))
            ref = result["inputs"][n]
            if (any(counts[k] != ref[k] for k in ("slices", "slice_bytes"))
                    or not 0 < counts["native_slices"] <= counts["slices"]
                    or not counts["string_table_finds"] >= ref["updates"]
                    or bool(counts["reused_stores"]) != (arm == "reuse")):
                raise ValueError(f"{arm}/{n}: {counts} vs {ref}")
            print(arm, n, counts, flush=True)
            result[arm][n] = counts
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
