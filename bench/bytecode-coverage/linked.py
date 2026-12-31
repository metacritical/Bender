#!/usr/bin/env python3
"""Capture two production AOT builds per catalog source on Apple Silicon.

Run with --catalog FILE --out EXTERNAL_DIRECTORY; repeat to resume. No image
is run. The C arm uses the same machine selection/recovery/capture policies as
the direct arm. AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
from bisect import bisect_left
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import csv
import fcntl
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import re
import signal
import struct
import subprocess
import tempfile
from threading import Event
import time


ROOT = Path(__file__).resolve().parents[2]
VM = ROOT / "build/bender"
ARMS = ("c", "direct")
FLAGS = ["--production", "--no-jit", "--no-pgo", "--no-incremental"]
STOP = Event()
ACTIVE = set()
POLICY = dict(BENDER_WPO_AOT_MACHINE="1", BENDER_WPO_AOT_RECOVERY="1",
              BENDER_WPO_MACHINE_CAPTURES="1", BENDER_WPO_NOTES="1",
              BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"),
              BENDER_TOOLS=str(ROOT / "tools"))
# The host linker consumes these saved objects in the ordinary driver command.
CC = '#!/bin/sh\nexec /usr/bin/clang -v -save-temps=obj -Wl,-map,"$PWD/link.map" "$@"\n'
# Independent whole-unit compiler registry reader, based on function-shapes'
# bytecode.ben. Verify against each real build's names/lengths and descriptors.
READER = r'''
(def args (dyn :args))
(def tool (string (os/getenv "BENDER_TOOLS") "/callgraph.ben"))
(def source (args 1))
(def profile (dofile (string (os/getenv "BENDER_TOOLS") "/wpo/build-profile.ben") :env (make-env)))
((get-in profile ['configure :value]) [source "--production" "--backend" "c" "--no-jit" "--no-pgo" "--no-incremental"])
(def env (make-env))
(put env *args* [tool source])
(dofile tool :env env :exit true)
(with [out (file/open (args 2) :wb)]
  (eachp [id info] (get-in env ['defs :ref 0])
    (def d (info :d))
    (file/write out (string/format "DEF\t%d\t%s\t%s\t%d\t%d\n" id (info :name) (info :source)
                                   (d :arity) (length (d :bytecode))))
    (eachp [pc op] (d :bytecode)
      (file/write out (string/format "INS\t%d\t%d\t%d\t%j\t%j\n" id pc
                         ((d :bytecode-words) pc) (get (d :sourcemap) pc) op)))))
'''


def save(path, obj):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(obj, indent=2, ensure_ascii=True) + "\n")
    tmp.replace(path)


def load(path):
    return json.loads(path.read_text())


def digest(path):
    with path.open("rb") as f:
        h = hashlib.sha256()
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def read(path):
    return path.read_text(errors="replace")


def invoke(dst, label, argv, env, seconds):
    if STOP.is_set():
        raise InterruptedError("capture interrupted")
    args = list(map(str, argv))
    start = time.monotonic()
    with (dst / (label + ".out")).open("wb") as out, (dst / (label + ".err")).open("wb") as err:
        proc = subprocess.Popen(args, cwd=dst, env=env, stdin=subprocess.DEVNULL, stdout=out,
                                stderr=err, start_new_session=True)
        ACTIVE.add(proc.pid)
        timed_out = False
        try:
            if STOP.is_set():
                os.killpg(proc.pid, signal.SIGKILL)
            proc.wait(timeout=seconds)
        except subprocess.TimeoutExpired:
            timed_out = True
        finally:
            # Also reap compiler descendants if the driver itself crashed.
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            proc.wait()
            ACTIVE.discard(proc.pid)
    if STOP.is_set():
        raise InterruptedError("capture interrupted")
    record = dict(argv=args, cwd=str(dst), exit=proc.returncode, timeout=timed_out,
                  limit_seconds=seconds, elapsed_seconds=round(time.monotonic() - start, 3))
    save(dst / (label + ".json"), record)
    return record


def classify(path, cataloged):
    if cataloged:
        return "catalog workload"
    if "/results/" in path:
        return "archived workload or probe"
    if any(s in path for s in ("/pi-sum/", "/matrix-index/", "/aot-parity/quicksort/", "/array-scan/fixture.ben",
                               "/aot-parity/self-call/", "/panel-lowering-recovery.ben")):
        return "nonstandalone harness fragment"
    if "/aot-parity/" in path and path.split("/aot-parity/")[1] in {
        "matrix-calls.ben", "small.ben", "small-diag.ben", "small-exact.ben", "small-fair.ben",
        "normal-check.ben", "normal-prep.ben", "mandel-panel.ben", "text-probe.ben", "vector-check.ben",
    }:
        return "nonstandalone harness fragment"
    if any(s in path for s in ("/desktop-jit/reduction-replay/", "examples/desktop-jit/",
                               "/desktop-jit/leaf.", "/feature-batches/clip.", "/study-kernels.",
                               "/bench-study-kernels.", "/native-continuation-chain.",
                               "/aot-loops/layout-indexed.", "/aot-loops/layout-nested.")):
        return "module or definition-only fixture"
    if any(s in path for s in ("study-emit.", "/jit-offline/", "/desktop-jit/emit.", "/desktop-jit/loop-profile.",
                               "/sa-copy-summary.", "/array-scan/sites.", "/array-clip/test-plan.",
                               "/profile-matrix/profile.", "/wpo-semantic-coverage.", "/wpo_semantic_loops.",
                               "/wpo_join_live.", "/wpo_physical.")):
        return "analysis or measurement driver"
    if path.startswith("test/") or "/aot-parity/" in path:
        return "test or benchmark fixture"
    return "benchmark or diagnostic"


def compile_stage(item, stage, base, env, seconds, retry=False):
    src = ROOT / item["source"]
    directory = base / "sources" / item["source"]
    directory.mkdir(parents=True, exist_ok=True)
    receipt = directory / (stage + ".json")
    history = []
    if receipt.exists():
        old = load(receipt)
        last = load(directory / old["attempt"] / "build.json")
        if not retry or not last["timeout"] or last["limit_seconds"] >= seconds:
            return
        history = [*old.get("earlier_attempts", []), old["attempt"]]
    dst = Path(tempfile.mkdtemp(prefix=stage + "-", dir=directory))
    if stage == "registry":
        argv = [VM, "--no-jit", base / "registry.ben", src, dst / "bytecode.tsv"]
    else:
        argv = [VM, "build", src, *FLAGS, "--backend", stage, "-o", dst / "image"]
    command = invoke(dst, "build", argv, env, seconds)
    # Keep the actual objects, generated C, image, link map and compiler
    # stderr (-v records Clang/ld argv). Intermediate Clang IR is redundant.
    for stem in ("native", "image"):
        for suffix in (".i", ".bc", ".s"):
            (dst / (stem + suffix)).unlink(missing_ok=True)
    save(receipt, dict(attempt=dst.name, exit=command["exit"], timeout=command["timeout"], earlier_attempts=history))


def prepare(catalog, base, seconds):
    git = lambda *args: subprocess.check_output(["git", *args], cwd=ROOT)
    revision = git("rev-parse", "HEAD").decode().strip()
    if revision != catalog["revision"] or platform.system() != "Darwin" or platform.machine() != "arm64":
        raise ValueError("catalog checkout and arm64 macOS host required")
    git("diff", "--quiet", "HEAD", "--", "src", "lib", ":(glob)tools/**/*.ben")
    version = subprocess.check_output([VM, "-v"], text=True).strip()
    if revision[:9] not in version:
        raise ValueError("runtime version does not match catalog revision")
    tracked = {r.split("\t", 1)[1]: r.split()[2]
               for r in git("ls-tree", "-r", "-z", "HEAD").decode().split("\0") if r}
    rows = catalog["catalog_rows"]
    files = []
    for path in catalog["sources"]:
        if path not in tracked or not path.endswith(".ben"):
            raise ValueError(f"not a tracked Bender source: {path}")
        raw = (ROOT / path).read_bytes()
        if hashlib.sha1(b"blob %d\0" % len(raw) + raw).hexdigest() != tracked[path]:
            raise ValueError(f"source differs from catalog revision: {path}")
        workloads = [r["suite"] + "/" + r["workload"] for r in rows if r["source"] == path]
        files.append(dict(source=path, sha256=hashlib.sha256(raw).hexdigest(),
                          role=classify(path, workloads), catalog_rows=workloads))
    if len({f["source"] for f in files}) != len(files):
        raise ValueError("duplicate paths in catalog")
    order = ["catalog workload", "benchmark or diagnostic", "test or benchmark fixture",
             "archived workload or probe", "module or definition-only fixture",
             "nonstandalone harness fragment", "analysis or measurement driver"]
    files.sort(key=lambda row: (order.index(row["role"]), row["source"]))
    env = dict(PATH="/usr/bin:/bin:/usr/sbin:/sbin", HOME=str(base), TMPDIR=str(base / "tmp"),
               LC_ALL="C", CC=str(base / "clang-keep"), **POLICY)
    config = dict(schema=1, revision=revision, bender=version, vm_sha256=digest(VM),
                  libbender_sha256=digest(ROOT / "build/libbender.a"), host=platform.platform(),
                  clang=subprocess.check_output(["/usr/bin/clang", "--version"], text=True).strip(),
                  environment=env, flags=FLAGS, tools_sha256={
                      k: hashlib.sha256(v.encode()).hexdigest()
                      for k, v in (("clang-keep", CC), ("registry.ben", READER))},
                  timeout_seconds=seconds, files=files)
    manifest = base / "capture.json"
    if manifest.exists():
        previous = load(manifest)
        # Source classifications and scheduling priority can be corrected
        # independently of immutable compiler inputs and completed builds.
        identities = {f["source"]: (f["sha256"], f["catalog_rows"]) for f in previous["files"]}
        if identities == {f["source"]: (f["sha256"], f["catalog_rows"]) for f in files}:
            previous["files"] = files
        if previous != config:
            raise ValueError("input, runtime or compiler policy changed; use a fresh capture directory")
    (base / "tmp").mkdir(exist_ok=True)
    for name, text in (("clang-keep", CC), ("registry.ben", READER)):
        (base / name).write_text(text)
    (base / "clang-keep").chmod(0o700)
    save(manifest, config)
    return files, env


def attempt(root, stage):
    return root / load(root / (stage + ".json"))["attempt"]


def why(dst):
    for stream in ("build.err", "build.out"):
        for line in read(dst / stream).splitlines():
            if re.search(r"error:|error in|failed|uncompiled |refused:|unknown symbol|panic:", line, re.I):
                if not line.startswith(("wpo-note", "native-skip")):
                    return line[:700]
    return "time limit" if load(dst / "build.json")["timeout"] else "compiler exited; see build.out and build.err"


def registry(dst):
    defs = {}
    path = dst / "bytecode.tsv"
    if not path.exists():
        return defs
    for line in read(path).splitlines():
        kind, ident, *values = line.split("\t")
        if kind == "DEF":
            name, source, arity, pcs = values
            defs[ident] = dict(name=name, source=source, arity=int(arity), pcs=int(pcs), words=[])
        elif kind == "INS":
            pc, word, _, _ = values
            if int(pc) != len(defs[ident]["words"]):
                raise ValueError("nonconsecutive compiler PCs")
            defs[ident]["words"].append(int(word))
        else:
            raise ValueError(f"unknown registry record {kind}")
    if any(len(d["words"]) != d["pcs"] for d in defs.values()):
        raise ValueError("incomplete registry bytecode")
    return defs


def listing(dst, label, argv, env):
    record = invoke(dst, label, ["/usr/bin/objdump", *argv], env, 60)
    if record["exit"] or record["timeout"]:
        raise ValueError(f"{label}: disassembler failed")
    text = read(dst / (label + ".out"))
    return text


INSTRUCTION = re.compile(r"^\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+\S", re.M)
SYMBOL = re.compile(r"^([0-9a-f]+) <([^>]+)>:", re.M)
DIRECT = re.compile(r"^_nx_arm64_(\d+)_body$")
OWNER = re.compile(r"(?:^_(?:nr|nf_|nx_(?:arm64_|machine_|hb_|wpo_unboxed_)?|"
                   r"nxpr_(?:fold|tree)_|machine_fn_|n_(?:link|guard)_)|_nx_)(\d+)(?=[_.]|$)")


def listing_body(start, addresses, words, stop, label):
    lo = bisect_left(addresses, start)
    hi = bisect_left(addresses, stop)
    if lo == hi or addresses[lo] != start:
        raise ValueError(f"{label}: no ARM64 instruction at {start:#x}")
    machine = b"".join(words[addr] for addr in addresses[lo:hi])
    return dict(start=hex(start), stop=hex(stop), instructions=hi - lo, listing=label + ".out",
                instruction_sha256=hashlib.sha256(machine).hexdigest())


def instruction_words(text):
    return {int(addr, 16): int(word, 16).to_bytes(4, "little")
            for addr, word in INSTRUCTION.findall(text)}


def object_bodies(dst, label, obj, env):
    # Only generated application .o files; never disassemble the runtime archive.
    text = listing(dst, label, ["-hrd", obj], env)
    ends = {int(base, 16) + int(size, 16) for size, base in re.findall(
        r"^\s*\d+\s+\S+\s+([0-9a-f]+)\s+([0-9a-f]+)\s+TEXT\b", text, re.M)}
    headers = [(int(addr, 16), name) for addr, name in SYMBOL.findall(text)]
    boundaries = sorted(ends | {a for a, _ in headers})
    words = instruction_words(text)
    addresses = sorted(words)
    return {name: listing_body(addr, addresses, words, boundaries[bisect_left(boundaries, addr) + 1], label)
            for addr, name in headers if name.startswith("_")}


def linked_bodies(dst, build, objects, env):
    # The map identifies the supplying object even for static functions whose
    # names also exist in libbender.a. Coalesce adjacent app-owned address ranges.
    text = read(build / "link.map")
    inputs = {int(i): Path(p) for i, p in re.findall(r"^\[\s*(\d+)\] (.+)$", text, re.M)}
    if not set(objects).issubset(inputs.values()):
        raise ValueError("saved object is missing from actual link map")
    sections = [(int(s, 16), int(s, 16) + int(n, 16)) for s, n in re.findall(
        r"^(0x\w+)\s+(0x\w+)\s+__TEXT\s+__text\S*$", text, re.M)]
    ranges, functions = [], {}
    for a, size, which, name in re.findall(r"^(0x\w+)\s+(0x\w+)\s+\[\s*(\d+)\] (.+)$", text, re.M):
        start, size, obj = int(a, 16), int(size, 16), inputs[int(which)]
        if obj not in objects or not size or not any(lo <= start < hi for lo, hi in sections):
            continue
        ranges.append((start, start + size))
        if name.startswith("_"):
            functions.setdefault(obj, {})[name] = (start, start + size)
    groups = []
    for a, b in sorted(ranges):
        if groups and groups[-1][1] >= a:
            groups[-1][1] = max(b, groups[-1][1])
        else:
            groups.append([a, b])
    linked = {obj: {} for obj in objects}
    for i, (lo, hi) in enumerate(groups):
        label = f"linked-{i}"
        text = listing(dst, label, ["-d", f"--start-address={lo:#x}", f"--stop-address={hi:#x}",
                                    build / "image"], env)
        words = instruction_words(text)
        addresses = sorted(words)
        for obj, symbols in functions.items():
            for name, (a, b) in symbols.items():
                if lo <= a < hi:
                    linked[obj][name] = listing_body(a, addresses, words, b, label)
    return linked


def function_map(out, code, analyzed):
    defs = {}
    for i, name, arity, pcs in re.findall(r"^def (\d+) (.+) arity (\d+) slots \d+ instrs (\d+)$", out, re.M):
        other = analyzed.get(i, {})
        matched = (name, int(arity), int(pcs)) == (other.get("name"), other.get("arity"), other.get("pcs"))
        defs[i] = dict(name=name, pcs=int(pcs), registry_id=i if matched else None,
                       registry_source=other.get("source") if matched else None,
                       registry_match="name/arity/PC count" if matched else "unmatched", symbols=[])
    for i, values in re.findall(r"static const uint32_t (?:nx_|nr)(\d+)_words\[\] = \{([^}]+)\}", code):
        raw = list(map(int, values.split(",")))
        if (d := defs.get(i)) and d["registry_id"] is not None:
            if analyzed[i]["words"] == raw:
                d["registry_match"] = "exact descriptor words and name/arity/PC count"
            else:
                d.update(registry_id=None, registry_source=None,
                         registry_match="descriptor differs; see generated C for actual words")
    return defs


def attribution(symbol, defs, wrappers):
    match = OWNER.search(symbol)
    if match and match[1] in defs:
        return match[1]
    if (name := wrappers.get(symbol)) is not None:
        hits = [i for i, d in defs.items() if d["name"] == name]
        if len(hits) == 1:
            return hits[0]
    return None


def analyze_arm(root, mode, analyzed, env):
    build = attempt(root, mode)
    native = build / "image-native"
    out, err = read(build / "build.out"), read(build / "build.err")
    code = read(native / "native.c") if (native / "native.c").exists() else ""
    defs = function_map(out, code, analyzed)
    refusals = dict(re.findall(r"^wpo-machine-refused (\d+) \S+ (.+)$", err, re.M))
    for i, details in defs.items():
        details["direct_decision"] = refusals.get(i, "no object body selected; no per-definition machine refusal logged"
                                                   ) if mode == "direct" else "C backend"
    record = dict(attempt=build.name, status="build failed", definitions=defs, objects={},
                  listings_directory=mode + "-listings", reported_direct_bodies=None,
                  linked_direct_bodies=[], executed=False)
    receipt = re.search(r"^direct AOT: (\d+) ARM64 object bodies", out, re.M)
    if receipt:
        record["reported_direct_bodies"] = int(receipt[1])
    linked_ok = load(build / "build.json")["exit"] == 0 and (build / "image").is_file()
    if not linked_ok:
        record["reason"] = why(build)
    dst = root / (mode + "-listings")
    dst.mkdir(exist_ok=True)
    wrappers = {}
    for name, cname in re.findall(r'\{ "([^"]+)", (\w+)_wrapper, NULL \}', code):
        wrappers["_" + cname] = wrappers["_" + cname + "_wrapper"] = name
    c_lines = {}
    for line_no, line in enumerate(code.splitlines(), 1):
        head = re.match(r"^(?:static |void |int|double |Bender)[^;={}]*?\b(\w+)\([^;{}]*\)\s*\{", line)
        if head:
            c_lines[head[1]] = line_no
    objects = {}
    for label, obj in (("launcher", build / "image.o"), ("generated-c", build / "native.o"),
                       ("direct", native / "native-arm64.o")):
        if obj.is_file() and obj.stat().st_size:
            objects[obj] = object_bodies(dst, label, obj, env)
        elif obj.is_file():
            record.setdefault("incomplete_objects", []).append(str(obj.relative_to(build)))
    linked = linked_bodies(dst, build, objects, env) if linked_ok else {}
    for obj, values in objects.items():
        actual = linked.get(obj, {})
        symbols = {}
        for s in sorted(set(values) | set(actual)):
            ident = attribution(s, defs, wrappers) if obj.name != "image.o" else None
            symbols[s] = dict(object=values.get(s), linked=actual.get(s), definition=ident)
            if obj.name == "native.o":
                symbols[s]["native_c_line"] = c_lines.get(s[1:].split(".")[0])
            if ident is not None:
                defs[ident]["symbols"].append(s)
            if DIRECT.fullmatch(s):
                defs[ident]["direct_decision"] = "direct object body emitted; no linked body"
                if s in actual:
                    record["linked_direct_bodies"].append(s)
                    defs[ident]["direct_decision"] = "direct object body linked"
        record["objects"][str(obj.relative_to(build))] = symbols
    if linked_ok:
        direct = native / "native-arm64.o"
        n = record["reported_direct_bodies"]
        if not {build / "native.o", build / "image.o"}.issubset(objects):
            raise ValueError("missing actual Clang objects")
        if mode == "direct":
            bodies = objects.get(direct, {})
            if (n is None or bool(n) != direct.is_file() or n != len(bodies)
                    or set(bodies) != set(record["linked_direct_bodies"])):
                raise ValueError("direct compiler receipt/object/linked bodies disagree")
        elif n is not None or direct.is_file() or record["linked_direct_bodies"]:
            raise ValueError("C backend included direct machine object")
        record["status"] = "linked"
    return record


def inventory(directory):
    # Includes compiler failures' partial artifacts and every assembly listing.
    return {str(p.relative_to(directory)): digest(p) for p in sorted(directory.rglob("*"))
            if p.is_file() and p.name not in ("result.json", "result.tmp")}


def analyze_source(item, base, env):
    root = base / "sources" / item["source"]
    path = root / "result.json"
    role = item["role"]
    boundary = (f"standalone workload comparison refused: {role}; build receipts describe only this original source input"
                if role in ("nonstandalone harness fragment", "module or definition-only fixture",
                            "analysis or measurement driver") else "source builds only; workload not executed")
    if path.exists():
        previous = load(path)
        if all(arm["status"] != "inspection failed" and arm.get("attempt") == attempt(root, mode).name
               for mode, arm in previous["arms"].items()) and previous["registry"] == attempt(root, "registry").name:
            if previous["role"] != role or previous.get("workload_boundary") != boundary:
                previous.update(role=role, workload_boundary=boundary)
                save(path, previous)
            return previous
    reg = attempt(root, "registry")
    defs = registry(reg) if load(reg / "build.json")["exit"] == 0 else {}
    result = dict(**item, registry=reg.name, registry_definitions=len(defs), arms={})
    result["sha256_source"] = result.pop("sha256")
    result["workload_boundary"] = boundary
    if not defs or load(reg / "build.json")["exit"]:
        result["registry_failure"] = why(reg)
    for mode in ARMS:
        try:
            result["arms"][mode] = analyze_arm(root, mode, defs, env)
        except (ValueError, IndexError, KeyError, OSError) as exc:
            if STOP.is_set():
                raise
            result["arms"][mode] = dict(status="inspection failed", reason=str(exc), executed=False)
    result["sha256"] = inventory(root)
    save(path, result)
    return result


def comparison(r):
    table = {}
    for mode in ARMS:
        arm = r["arms"][mode]
        for i, d in arm.get("definitions", {}).items():
            # Unmatched build IDs must not manufacture a bytecode pairing.
            key = d["registry_id"] if d["registry_id"] is not None else (mode, i)
            row = table.setdefault(key, dict(source=r["source"], role=r["role"], registry_id=d["registry_id"],
                                             name=d["name"], bytecode_pcs=d["pcs"]))
            row[mode + "_definition"] = i
            row[mode + "_bytecode_match"] = d["registry_match"]
            row[mode + "_status"] = arm["status"]
            row[mode + "_linked"] = " ".join(
                s for symbols in arm["objects"].values() for s in d["symbols"] if symbols.get(s, {}).get("linked"))
            if mode == "direct":
                row["direct_object"] = " ".join(s for s in d["symbols"] if DIRECT.fullmatch(s))
                row["direct_decision"] = d["direct_decision"]
    return table.values()


def summarize(base, items, verify_only=False):
    rows = []
    functions = []
    for item in items:
        r = load(base / "sources" / item["source"] / "result.json")
        functions.extend(comparison(r))
        row = {k: r[k] for k in ("source", "role", "registry_definitions")}
        for mode in ARMS:
            arm = r["arms"][mode]
            row[mode] = arm["status"]
            row[mode + "_reason"] = arm.get("reason")
        arm = r["arms"]["direct"]
        row["reported_direct_bodies"] = arm.get("reported_direct_bodies")
        row["linked_direct_bodies"] = len(arm.get("linked_direct_bodies", []))
        rows.append(row)
    summary = dict(sources=len(rows), executed_images=0, arms={
        m: dict(Counter(r[m] for r in rows)) for m in ARMS},
        comparison_rows=len(functions),
        linked_direct_bodies=sum(r["linked_direct_bodies"] for r in rows),
        direct_linked_zero=sum(r["direct"] == "linked" and r["reported_direct_bodies"] == 0 for r in rows),
        direct_linked_positive=sum(r["linked_direct_bodies"] > 0 for r in rows))
    index = dict(summary=summary, files=rows)
    columns = ["source", "role", "registry_id", "name", "bytecode_pcs", "c_definition", "c_bytecode_match",
               "c_status", "c_linked", "direct_definition", "direct_bytecode_match", "direct_status",
               "direct_object", "direct_linked", "direct_decision"]
    tsv = io.StringIO()
    writer = csv.DictWriter(tsv, columns, delimiter="\t", lineterminator="\n")
    writer.writeheader()
    writer.writerows(functions)
    if verify_only:
        if load(base / "index.json") != index or read(base / "comparison.tsv") != tsv.getvalue():
            raise ValueError("coverage index or function comparison does not match file receipts")
    else:
        save(base / "index.json", index)
        (base / "comparison.tsv").write_text(tsv.getvalue())
    print(json.dumps(summary))


def interrupt(signum, frame):
    STOP.set()
    for pid in tuple(ACTIVE):
        try:
            os.killpg(pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
    raise KeyboardInterrupt


def verify_direct_bytes(path, bodies, stage):
    """Compare disassembler words with the backing Mach-O __text bytes."""
    with path.open("rb") as f:
        header = f.read(32)
        magic, cpu = struct.unpack_from("<II", header)
        if (magic, cpu) != (0xFEEDFACF, 0x0100000C):
            raise ValueError(f"expected an arm64 Mach-O file: {path}")
        sections = []
        for _ in range(struct.unpack_from("<I", header, 16)[0]):
            cmd, size = struct.unpack("<II", f.read(8))
            data = f.read(size - 8)
            if cmd == 0x19:  # LC_SEGMENT_64
                for i in range(struct.unpack_from("<I", data, 56)[0]):
                    s = 64 + i * 80
                    if data[s:s + 16].split(b"\0")[0] == b"__text":
                        sections.append(struct.unpack_from("<QQI", data, s + 32))
        for name, symbol in bodies.items():
            listing = symbol[stage]
            a, b = (int(listing[k], 16) for k in ("start", "stop"))
            offset = next((off + a - base for base, length, off in sections if base <= a < b <= base + length), None)
            if offset is None or b - a != listing["instructions"] * 4:
                raise ValueError(f"{path}:{name}: incomplete direct body listing")
            f.seek(offset)
            if hashlib.sha256(f.read(b - a)).hexdigest() != listing["instruction_sha256"]:
                raise ValueError(f"{path}:{name}: disassembly differs from machine bytes")


def verify(root, item, config):
    r = load(root / "result.json")
    if (inventory(root) != r["sha256"] or r["source"] != item["source"] or item["sha256"] != r["sha256_source"] or
            set(r["arms"]) != set(ARMS) or digest(ROOT / item["source"]) != r["sha256_source"]):
        raise ValueError(f"artifact integrity failure: {item['source']}")
    for mode, arm in r["arms"].items():
        dst = attempt(root, mode)
        cmd = load(dst / "build.json")
        original = Path(config["environment"]["BENDER_TOOLS"]).parent
        recorded = Path(config["environment"]["HOME"]) / "sources" / item["source"] / dst.name
        expected = list(map(str, [original / "build/bender", "build", original / item["source"],
                                  *FLAGS, "--backend", mode, "-o", recorded / "image"]))
        if cmd["argv"] != expected or arm["executed"] or arm["status"] == "inspection failed":
            raise ValueError(f"{item['source']}:{mode}: invalid command or incomplete inspection")
        if arm["status"] == "linked":
            if cmd["exit"] or not (dst / "image").is_file():
                raise ValueError(f"{item['source']}:{mode}: missing successful build")
            n = arm["reported_direct_bodies"]
            bodies = arm["objects"].get("image-native/native-arm64.o", {})
            if mode == "direct" and (n != len(bodies) or set(bodies) != set(arm["linked_direct_bodies"])
                    or any(not s["linked"] or not s["object"] or s["definition"] is None for s in bodies.values())):
                raise ValueError(f"{item['source']}: unidentified direct machine bodies")
            if bodies:
                verify_direct_bytes(dst / "image-native/native-arm64.o", bodies, "object")
                verify_direct_bytes(dst / "image", bodies, "linked")
        elif arm["status"] != "build failed" or not arm.get("reason") or cmd["exit"] == 0:
            raise ValueError(f"{item['source']}:{mode}: missing compiler failure evidence")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--catalog", required=True, type=Path)
    p.add_argument("--out", required=True, type=Path)
    p.add_argument("--timeout", type=int, default=90)
    p.add_argument("--retry-timeouts", type=int, default=240,
                   help="retry timed-out stages once, in a fresh directory; 0 disables retry")
    p.add_argument("--jobs", type=int, choices=[1, 2], default=2)
    p.add_argument("--compile-only", action="store_true")
    p.add_argument("--verify", action="store_true", help="verify the completed capture without rebuilding")
    p.add_argument("--math", action="store_true", help="enable ranges, edge facts and recovery copies")
    p.add_argument("--double", action="store_true", help="also replace proven binary64 products by two")
    args = p.parse_args()
    # Pin both consumers to the same requested experimental policy. Explicitly
    # reject a verification run with missing switches. AI-authored by OpenAI GPT-6.3 Astra.
    if args.double and not args.math:
        p.error("--double requires --math for this comparison")
    if args.math:
        POLICY.update({"BENDER_WPO_MACHINE_" + key: "1"
                       for key in ("RANGES", "EDGE_FACTS", "RECOVERY_COPIES")})
    if args.double:
        POLICY["BENDER_WPO_MACHINE_DOUBLE"] = "1"
    base = args.out.resolve()
    if base == ROOT or ROOT in base.parents or args.timeout <= 0:
        p.error("use an external output directory and a positive timeout")
    base.mkdir(mode=0o700, parents=True, exist_ok=True)
    with (base / "lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        for sig in (signal.SIGINT, signal.SIGTERM):
            signal.signal(sig, interrupt)
        catalog = load(args.catalog)
        if args.verify:
            config = load(base / "capture.json")
            items = config["files"]
            if (config["revision"] != catalog["revision"] or config["flags"] != FLAGS
                    or sorted(i["source"] for i in items) != sorted(catalog["sources"])
                    or {k: v for k, v in config["environment"].items() if k.startswith("BENDER_WPO_")} !=
                       {k: v for k, v in POLICY.items() if k.startswith("BENDER_WPO_")}
                    or any(digest(base / k) != v for k, v in config["tools_sha256"].items())):
                raise ValueError("catalog or build policy differs from captured inventory")
            for item in items:
                verify(base / "sources" / item["source"], item, config)
            summarize(base, items, verify_only=True)
            return
        items, env = prepare(catalog, base, args.timeout)
        with ThreadPoolExecutor(args.jobs) as pool:
            stages = [(item, stage) for item in items for stage in (*ARMS, "registry")]
            for _ in pool.map(lambda x: compile_stage(*x, base, env, args.timeout), stages):
                pass
            if args.retry_timeouts > args.timeout:
                for _ in pool.map(lambda x: compile_stage(*x, base, env, args.retry_timeouts, retry=True), stages):
                    pass
            if not args.compile_only:
                for r in pool.map(lambda x: analyze_source(x, base, env), items):
                    print(r["source"], *(r["arms"][m]["status"] for m in ARMS), flush=True)
                summarize(base, items)


if __name__ == "__main__":
    main()
