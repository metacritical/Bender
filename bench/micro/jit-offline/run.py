"""AI-authored offline executor comparison for the eight vendored Julia microbenchmarks."""
import argparse
import difflib
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
SUITE = Path("bench/micro/upstream/bender/perf.ben")
ADAPTER = REPO / "tools/jit-executor-unit.ben"
REFERENCE = HERE.parent / "vm-pgo/results-2026-12-01.json"
PRIMARY = {
    "recursion_fibonacci": "fib",
    "parse_integers": "parseintperf",
    "userfunc_mandelbrot": "mandelperf",
    "recursion_quicksort": "sortperf",
    "iteration_pi_sum": "pisum",
    "matrix_statistics": "randmatstat",
    "matrix_multiply": "randmatmul",
    "print_to_file": "printfd",
}
SETTINGS = {
    "BENDER_NO_PROFILE": "1",
    "BENDER_TIMESLICE": "1",
    "BENDER_NATIVE_EXECUTORS": "1",
    "BENDER_NATIVE_SCALAR_STRIPS": "1",
    "OPENBLAS_NUM_THREADS": "1",
    "OMP_NUM_THREADS": "1",
    "VECLIB_MAXIMUM_THREADS": "1",
}
FLAGS = [
    "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math",
    "-ffp-contract=off", "-w", "-DBENDER_AOT_NATIVE_INIT",
]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def sha(path):
    return digest(path.read_bytes())


def execute(root, receipt, env, label, *argv, log=True):
    argv = list(map(str, argv))
    p = subprocess.run(argv, cwd=REPO, env=env, stdin=subprocess.DEVNULL,
                       capture_output=True, text=True, timeout=600)
    receipt["commands"][label] = {"argv": argv, "exit_status": p.returncode}
    if log:
        (root / f"{label}.log").write_text(p.stdout + p.stderr)
    require(p.returncode == 0, f"{label}: exit {p.returncode}\n{p.stderr}\n{p.stdout if log else ''}")
    return p


def index_graph(output):
    defs, names, calls, skips, debug = {}, {}, {}, {}, {}
    for line in output.splitlines():
        if m := re.fullmatch(r"def (\d+) (\S+) arity (\d+) slots (\d+) instrs (\d+)", line):
            idx, name, arity, slots, instrs = m.groups()
            idx = int(idx)
            require(name not in names, f"ambiguous AOT definition {name}")
            defs[idx] = dict(name=name, arity=int(arity), slots=int(slots), instructions=int(instrs))
            names[name] = idx
        elif m := re.fullmatch(r"calls (\d+) (\d+)", line):
            caller, callee = map(int, m.groups())
            calls.setdefault(caller, set()).add(callee)
        elif m := re.fullmatch(r"native-skip (\d+) (\S*) (.+)", line):
            idx, _, reason = m.groups()
            skips[int(idx)] = reason
        elif m := re.fullmatch(r"exec-debug (\d+) .+? src=.+? (eligible=.+)", line):
            idx, facts = m.groups()
            debug[int(idx)] = facts
    require(not any(x.startswith("uncompiled ") for x in output.splitlines()), "callgraph compile failed")
    require("native-lib 0 kernels " in output, "baseline now emits Tier-A wrappers; update attribution")
    by_benchmark = {}
    for bench, name in PRIMARY.items():
        primary = names[name]
        todo, seen = [primary], set()
        while todo:
            idx = todo.pop()
            if idx not in seen:
                seen.add(idx)
                todo.extend(calls.get(idx, ()))
        by_benchmark[bench] = {"primary": primary, "helpers": sorted(seen - {primary})}
    targets = sorted({i for r in by_benchmark.values() for i in [r["primary"], *r["helpers"]]})
    require(len(targets) == 20, f"named workload census changed: {[defs[i]['name'] for i in targets]}")
    return defs, skips, debug, targets, by_benchmark


def adapter_rows(output, targets):
    result, shape = {}, {}
    for line in output.splitlines():
        kind, idx, *fields = line.split("\t")
        idx = int(idx)
        if kind == "adapter":
            status, *extra = fields
            require(idx not in result and (status, len(extra)) in {("ok", 0), ("refused", 1)}, line)
            result[idx] = {"status": status}
            if extra:
                result[idx]["refusal_jdn"] = extra[0]
        elif kind == "shape":
            require(idx not in shape and len(fields) == 3, line)
            shape[idx] = dict(zip(("backedge", "loop_eligibility", "leaf_eligibility"), fields))
        else:
            raise ValueError(f"unexpected extractor output: {line}")
    require(sorted(result) == sorted(shape) == targets, "missing or extra adapter result")
    return result, shape


def descriptor_slots(tu, manifest):
    ends = list(re.finditer(rb"(?m)^static const BenderNativeCode nx_(\d+)_code = \{[^\n]*\};\n", tu))
    ids = [int(m[1]) for m in ends]
    require(ids == list(manifest), "descriptor anchors do not match ordered AOT manifest")
    starts = [0] + [m.end() for m in ends[:-1]]
    return {idx: (start, end.end()) for idx, start, end in zip(ids, starts, ends)}


def compare_body(root, tu, span, idx, words, body):
    start, end = span
    slot = tu[start:end]
    word_anchor = f"static const uint32_t nx_{idx}_words[] = {{{words}}};\n".encode()
    require(slot.count(word_anchor) == 1 and tu.count(word_anchor) == 1,
            f"extractor and real AOT instruction words disagree at id {idx}")
    require(body.count(word_anchor) == 1
            and len(re.findall(rb"(?m)^static const BenderNativeCode nx_" + str(idx).encode() + rb"_code = ", body)) == 1,
            f"adapter is not a complete body for id {idx}")
    # A strict suffix comparison includes every supplied byte, including the
    # per-body preprocessor prelude and descriptor. The match must occur only
    # once in the pristine TU and end at the expected id's descriptor line.
    match = slot.endswith(body) and slot.count(body) == 1 and tu.count(body) == 1
    result = {"status": "identical" if match else "different",
              "body_bytes": len(body), "body_sha256": digest(body),
              "aot_anchored_slot_sha256": digest(slot),
              "aot_words_sha256": digest(word_anchor)}
    if match:
        result["aot_byte_span"] = [end - len(body), end]
        result["aot_body_sha256"] = digest(tu[end - len(body):end])
    else:
        diff = "".join(difflib.unified_diff(slot.decode().splitlines(keepends=True),
                                           body.decode().splitlines(keepends=True),
                                           fromfile=f"normal AOT id {idx}", tofile=f"adapter id {idx}"))
        (root / f"{idx}.diff").write_text(diff)
        result["diff"] = diff
    return result


def observe_all(tu):
    # Keep the normal work-profile support, and add uncapped rows including
    # zeros. Apply only AFTER comparing bodies, and identically to both arms.
    anchor = b"    for (int field = 0; field < 2; field++) {\n"
    addition = rb'''    fprintf(f, "  \"all_executors\":[");
    for (size_t i = 0; i < n; i++) {
        fprintf(f, "%s\n    {\"id\":%d,\"name\":", i ? "," : "", rows[i].id);
        bender_work_json_string(f, rows[i].name);
        fprintf(f, ",\"entries\":%" PRIu64 ",\"ops\":%" PRIu64
                   ",\"vm_exits\":%" PRIu64 ",\"chained_calls\":%" PRIu64 "}",
                rows[i].entries, rows[i].ops, rows[i].exits, rows[i].chains);
    }
    fprintf(f, "\n  ],\n");
'''
    require(tu.count(anchor) == 1, "work telemetry insertion anchor is not unique")
    return tu.replace(anchor, addition + anchor)


def validate(root, receipt, env, binary, manifest, reference, observed=True, label=None):
    label = label or binary.name
    output = root / f"{label}.print"
    profile = root / f"{label}.work.json"
    argv = [binary, "--work-profile", profile] if observed else [binary]
    p = execute(root, receipt, dict(env, BENDER_MICRO_CHECK_FILE=str(output)), f"{label}-run", *argv, log=False)
    # The original suite's own timer rows are discarded, never saved or compared.
    rows = [line.split(",")[1:] for line in p.stdout.splitlines() if line.startswith("check,")]
    (root / f"{label}.checks").write_text("".join(",".join(row) + "\n" for row in rows))
    (root / f"{label}.stderr").write_text(p.stderr)
    require([r[0] for r in rows] == list(PRIMARY), f"{label}: missing/repeated check rows: {rows}")
    values = dict(rows)
    print_bytes, print_sha = output.stat().st_size, sha(output)
    require(values == reference["returned_values"]["standard"] and print_bytes == reference["print_bytes"]
            and print_sha == reference["print_sha256"], f"{label}: wrong checks {values}, print {print_bytes} {print_sha}")
    require("registration refused" not in p.stderr, f"{label}: {p.stderr}")
    entry = {"oracle": "passed", "return_values": values, "print_bytes": print_bytes, "print_sha256": print_sha,
             "binary_sha256": sha(binary), "stderr": p.stderr}
    if observed:
        data = json.loads(profile.read_text())
        rows = data["all_executors"]
        require({r["id"]: r["name"] for r in rows} == manifest and len(rows) == len(manifest),
                f"{label}: uncapped profile does not cover the full manifest")
        require(sum(r["ops"] for r in rows) == data["deterministic"]["native_ops"], f"{label}: inconsistent native ops")
        require(sum(r["entries"] for r in rows) == data["deterministic"]["native_entries"], f"{label}: inconsistent entries")
        entry["work"] = {key: data[key] for key in ("deterministic", "advisory_gc", "all_executors")}
    return entry


def work_comparison(a, b):
    totals = {k: [v, b["deterministic"][k]] for k, v in a["deterministic"].items()
              if v != b["deterministic"][k]}
    per_id = {r["id"]: r for r in b["all_executors"]}
    different = [{"id": r["id"], "name": r["name"],
                  "fields": {k: [r[k], other[k]] for k in ("entries", "ops", "vm_exits", "chained_calls")
                             if r[k] != other[k]}}
                 for r in a["all_executors"] if r != (other := per_id[r["id"]])]
    # Preserve the original strict gate, including order and every executor,
    # even non-workload executors. GC counters are advisory in the producer.
    equal = a["deterministic"] == b["deterministic"] and a["all_executors"] == b["all_executors"]
    return {"equal": equal, "totals_left_right": totals, "executors_left_right": different}


def run(root, cc, build):
    vm = build / "bender"
    archive = build / "libbender.a"
    # The AOT CLI derives its compiler search paths from the parent of its
    # tools directory. Use this checkout's emitter and the selected runtime
    # together without installing anything into either checkout.
    layout = root / "aot-root"
    layout.mkdir()
    (layout / "tools").symlink_to(REPO / "tools", target_is_directory=True)
    (layout / "src").symlink_to(REPO / "src", target_is_directory=True)
    (layout / "build").symlink_to(build, target_is_directory=True)
    settings = dict(SETTINGS, BENDER_TOOLS=str(layout / "tools"))
    flags = [*FLAGS, "-I", str(build), "-I", str(REPO / "src/include")]
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(settings, CC=cc)
    require((build / ".native-executors-mode").read_text().strip() == "enabled",
            "requires standard `make NATIVE_EXECUTORS=1` runtime")
    require(re.search(r"(?m)^#define BENDER_QUANTUM_BUDGET 200$", (REPO / "src/core/state.h").read_text()),
            "runtime's default scheduling budget changed")
    reference = json.loads(REFERENCE.read_text())["validation"]
    receipt = {
        "authorship": "AI-authored offline executor experiment under user direction",
        "host": platform.platform(), "env": settings, "aot_only_env": {"BENDER_EXEC_DEBUG": "1"},
        "scheduler_default_quantum_credits": 200, "commands": {},
        "reference": {"return_values": reference["returned_values"]["standard"],
                      "print_bytes": reference["print_bytes"], "print_sha256": reference["print_sha256"]},
        "runtime_inputs": {str(p): sha(p) for p in [vm, archive, build / "bender.h"]},
        "inputs_sha256": {str(p.relative_to(REPO)): sha(p) for p in [
            REPO / SUITE, ADAPTER, HERE / "extract.ben", Path(__file__).resolve(), REFERENCE,
            REPO / "tools/loop-executor.ben", REPO / "tools/callgraph-executors.ben",
            REPO / "tools/callgraph-native-lib.ben", REPO / "tools/mkimage.ben",
            REPO / "tools/work-profile-template.c", REPO / "src/core/state.h",
        ]},
    }
    receipt["revision"] = execute(root, receipt, env, "revision", "git", "rev-parse", "HEAD").stdout.strip()
    receipt["vm_reported_version"] = execute(root, receipt, env, "vm-version", vm, "-v").stdout.strip()
    receipt["cc"] = execute(root, receipt, env, "cc-version", cc, "--version").stdout.strip()
    normal = root / "normal"
    aot = execute(root, receipt, dict(env, BENDER_EXEC_DEBUG="1"), "normal-aot",
                  vm, "--aot", SUITE, "--native", "--no-auto-pgo", "-o", normal)
    defs, skips, debug, targets, suites = index_graph(aot.stdout)
    receipt["benchmarks"] = suites
    receipt["callgraph_log_sha256"] = digest(aot.stdout.encode())
    image = root / "normal.c"
    ndir = root / "normal-native"
    tu_path = ndir / "native.c"
    manifest = {int(i): n for i, n in (line.split() for line in (ndir / "native-executors.txt").read_text().splitlines())}
    cont = (ndir / "native-continuations.txt").read_text().splitlines()
    receipt["aot"] = {"image_c_sha256": sha(image), "native_c_sha256": sha(tu_path),
                      "executors": manifest, "native_continuations": cont, "tier_a_kernels": 0}
    receipt["aot"]["noncontributing_executors"] = {i: n for i, n in manifest.items() if i not in targets}
    extracted = execute(root, receipt, env, "extract", vm, HERE / "extract.ben", SUITE, root,
                        *(f"{i}:{defs[i]['name']}" for i in targets))
    adapter, shape = adapter_rows(extracted.stdout, targets)
    tu = tu_path.read_bytes()
    slots = descriptor_slots(tu, manifest)
    swaps, rows = {}, {}
    # Every unit defines the SAME getter symbol; link exactly one object per
    # harness. Call the getter to check the object exposes a descriptor, but
    # do not register it or run its executor in this smoke test.
    smoke = root / "unit-link.c"
    smoke.write_text("""#include <bender.h>
const BenderNativeCode *bender_jit_executor_unit_v1(void);
int main(void) { return bender_jit_executor_unit_v1() == 0; }
""")
    for idx in targets:
        name = defs[idx]["name"]
        row = dict(defs[idx], shape=shape[idx], aot_debug=debug[idx],
                   tier_a={"status": "refused", "reason": skips[idx]}, adapter=adapter[idx])
        row["adapter"]["entrypoint"] = "emit" if shape[idx]["backedge"] == "loop" else "emit-leaf"
        rows[idx] = row
        row["tier_b"] = "emitted" if idx in manifest else "not emitted"
        words = (root / f"{idx}.words").read_text()
        require(len(words.split(",")) == row["instructions"], f"wrong disassembly for {name}")
        row["disassembled_words_sha256"] = digest(words.encode())
        if adapter[idx]["status"] == "refused":
            row["disassembly_sha256"] = sha(root / f"{idx}.disasm")
            row["selected_image_body"] = "AOT fallback" if idx in manifest else "VM fallback"
            continue
        body = (root / f"{idx}.body.c").read_bytes()
        unit = root / f"{idx}.unit.c"
        obj = root / f"{idx}.unit.o"
        binary = root / f"unit-link-{idx}"
        execute(root, receipt, env, f"compile-unit-{idx}", cc, *flags, "-c", unit, "-o", obj)
        execute(root, receipt, env, f"link-unit-{idx}", cc, *flags, smoke, obj, archive,
                "-lm", "-lpthread", "-o", binary)
        execute(root, receipt, env, f"run-unit-link-{idx}", binary)
        row["unit"] = {"unit_c_sha256": sha(unit), "object_sha256": sha(obj),
                       "getter_smoke_binary_sha256": sha(binary)}
        if idx not in slots:
            row["comparison"] = {"status": "no normal AOT executor anchor"}
            row["selected_image_body"] = "VM fallback"
            continue
        cmp = compare_body(root, tu, slots[idx], idx, words, body)
        row["comparison"] = cmp
        row["selected_image_body"] = "AOT fallback"
        if cmp["status"] == "identical":
            swaps[idx] = (*cmp["aot_byte_span"], body)
            row["selected_image_body"] = "adapter substitution"
    require(swaps, "no matched bodies were substituted")
    receipt["definitions"] = rows
    receipt["substituted_ids"] = sorted(swaps)
    parts, cursor = [], 0
    for start, end, body in sorted(swaps.values()):
        require(cursor <= start < end, "overlapping substitution")
        parts.extend((tu[cursor:start], body))
        cursor = end
    parts.append(tu[cursor:])
    alternative = b"".join(parts)
    require(alternative == tu, "equal-body substitutions changed unrelated AOT bytes")
    receipt["aot"]["substituted_c_sha256"] = digest(alternative)
    receipt["validation"] = {"normal": validate(root, receipt, env, normal, manifest, reference, observed=False)}
    for label, text in (("aot-observed", tu), ("adapter-observed", alternative)):
        observed = root / f"{label}.c"
        observed.write_bytes(observe_all(text))
        binary = root / label
        execute(root, receipt, env, f"compile-link-{label}", cc, *flags, image, observed,
                archive, "-lm", "-lpthread", "-o", binary)
        result = validate(root, receipt, env, binary, manifest, reference)
        result["native_tu_sha256"] = sha(observed)
        receipt["validation"][label] = result
    validation = receipt["validation"]
    a = validation["aot-observed"]["work"]
    b = validation["adapter-observed"]["work"]
    parity = work_comparison(a, b)
    receipt["work_parity_gate"] = parity
    if not parity["equal"]:
        # A timer-dependent branch may vary even with byte-identical inputs.
        # Same-binary controls characterize variation; they never excuse it.
        binary = root / "aot-observed"
        controls = receipt["same_binary_controls"] = {}
        for number in (1, 2):
            label = f"aot-observed-repeat-{number}"
            result = validate(root, receipt, env, binary, manifest, reference, label=label)
            controls[label] = work_comparison(a, result.pop("work"))
            validation[label] = result
    for idx in targets:
        rows[idx]["activated_in_both_images"] = all(
            any(r["id"] == idx and r["entries"] > 0 and r["ops"] > 0 for r in arm["all_executors"])
            for arm in (a, b))
    inactive = [idx for idx in swaps if not rows[idx]["activated_in_both_images"]]
    receipt["substituted_activation_gate"] = {"passed": not inactive, "inactive_ids": inactive}
    for suite in suites.values():
        ids = [suite["primary"], *suite["helpers"]]
        suite["aot_emitted_ids"] = [idx for idx in ids if idx in manifest]
        suite["substituted_active_ids"] = [
            idx for idx in ids if idx in swaps and rows[idx]["activated_in_both_images"]]
    (root / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(root / "receipt.json", flush=True)
    require(parity["equal"], f"substituted image did not execute the same deterministic work as AOT: {parity}")
    require(not inactive, f"substituted body did not execute: {inactive}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?", help="new scratch directory; defaults to $TMPDIR/opencode")
    parser.add_argument("--build", type=Path, default=REPO / "build",
                        help="executor-enabled Make build directory (can be in a separate checkout)")
    parser.add_argument("--cc", default="cc", help="host C compiler executable")
    args = parser.parse_args()
    cc = shutil.which(args.cc)
    require(cc, f"C compiler not found: {args.cc}")
    if args.directory is None:
        scratch = Path(tempfile.gettempdir()) / "opencode"
        scratch.mkdir(exist_ok=True)
        root = Path(tempfile.mkdtemp(dir=scratch, prefix="jit-offline-"))
    else:
        root = args.directory.resolve()
        root.mkdir(mode=0o700, parents=True, exist_ok=False)
    print(f"scratch: {root}", flush=True)
    run(root, str(Path(cc).resolve()), args.build.resolve())


if __name__ == "__main__":
    main()
