"""Measure canonical N-body and verify the retained macOS ARM64 evidence offline.

AI-authored by OpenAI GPT-6.2 Sol Fast.

Capture: python3 -B bench/wpo_array_math.py --out /absolute/new-directory
Dense:   python3 -B bench/wpo_array_math.py --dense --out /absolute/new-directory
Verify:  python3 -B bench/wpo_array_math.py --verify /path/to/capture --csv /path/to/new.csv
"""

import argparse
import csv
import json
import math
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import time

import wpo_array_transfer as transfer
from wpo_array_length import check_compile
from wpo_array_write import (
    SHARED_MARKER, MARKER as WRITE_MARKER, artifact, build_files, command_paths,
    common_settings, generated_files, probe_build, tool_command,
)
from wpo_pair_count import CC_OPTIONS, record_compiler
from wpo_pair_report import fields, hash_value, matches, original_path, positive_ms, require, same_record, unique_object
from wpo_spec_layout import AOT_FLAGS, C_FLAGS, GAME, REGISTRATION, ROOT, SIZES as GAME_SIZES, TIMEOUT, sha256


SCHEMA = "array-math-nbody-v1"
DENSE_SCHEMA = "array-dense-nbody-v1"
SIZES = GAME_SIZES["nbody"]
ARMS = ("wpo", "math", "multi", "c")
BENDER_ARMS = ARMS[:-1]
PROBES = tuple(f"{arm}-probe" for arm in BENDER_ARMS)
LABELS = dict(zip(ARMS, ("wpo", "wpo+global-arrays+array-math", "wpo+global-arrays+array-math+array-multi", "c")))
COMPARISONS = (("math", "wpo"), ("multi", "wpo"), ("multi", "math"), ("c", "wpo"))
FEATURES = ("shared", "math", "multi", "advance")
DENSE_ARMS = ("wpo", "multi", "dense", "c")
DENSE_PROBES = tuple(f"{arm}-probe" for arm in DENSE_ARMS[:-1])
LABELS["dense"] = LABELS["multi"] + "+array-dense"
DENSE_COMPARISONS = (("multi", "wpo"), ("dense", "wpo"), ("dense", "multi"), ("c", "wpo"))
DENSE_FEATURES = (*FEATURES, "dense")
DENSE_SWITCH = "BENDER_WPO_ARRAY_DENSE"
DENSE_MARKER = b"/* WPO dense array storage */"
MARKERS = {
    "math": b"/* WPO shared exact math */",
    "multi": b"/* WPO shared multiple writers */",
    "write": WRITE_MARKER,
}
CANONICAL = {
    "nbody.ben": ("nbody.ben", "0422131ee696b259795dbcaf69bb0a9573e7e8e5cf55595e29669a11df0d2e69"),
    "nbody.c": ("ports/c/nbody.c", "6079f54baf34de2e284cadd1296688bd06682cd67b2ed77248142ea30843d4d2"),
    "nbody.1000.out": ("expected/nbody.1000.out", "76de83d6d51a74f82828547423f516e7815cfe8cfea6290a2831aa173f806de7"),
    "nbody.5000000.out": ("expected/perf/nbody.5000000.out", "a209785651d3f855b56ffcac6bce1eda49dff67124f34418aedd4ddb91c384c8"),
}
CALLER = re.compile(rb"^static BenderNativeStep (nx_[0-9]+)\([^;\n]*\) \{", re.M)
LABEL = re.compile(rb"^([0-9a-f]+) <([^>]+)>:$", re.M)
INSN = re.compile(rb"^[ \t]*([0-9a-f]+):[ \t]+(\S+)([^\n]*)", re.M)
BRANCH = re.compile(rb"[ \t]+(?:0x)?([0-9a-f]+)\b")
STOCK_ROWS = (
    rb"(length)=([0-9]+)", rb"(write)=([0-9]+)", rb"(boxed)=([0-9]+) (strip)=([0-9]+)",
    rb"(linked)=([0-9]+) (recovered)=([0-9]+)", rb"(arithmetic)=([0-9]+)",
)


def panel_arms(dense):
    return (DENSE_ARMS, DENSE_PROBES) if dense else (ARMS, PROBES)


def orders(dense=False):
    arms, _ = panel_arms(dense)
    rename = dict(zip(transfer.ARMS, arms))
    sizes = dict(zip(transfer.SIZES, SIZES))
    for block in transfer.block_orders():
        yield [(sizes[n], rename[arm]) for n, arm in block]


def build_plan(root, out, cc, objdump, dense=False):
    arms, _ = panel_arms(dense)
    plan = {}
    for arm in arms:
        if arm == "c":
            argv = [cc, *CC_OPTIONS, *C_FLAGS, "nbody.c", "-o", arm, "-lm"]
            settings = {}
        else:
            argv = [str(root / "build/bender"), "--aot", "nbody.ben", *AOT_FLAGS, "-o", str(out / arm)]
            settings = transfer.build_settings("off")
            settings.update(BENDER_WPO_GLOBAL_ARRAYS=str(int(arm != "wpo")),
                            BENDER_WPO_ARRAY_MATH=str(int(arm != "wpo")),
                            BENDER_WPO_ARRAY_MULTI=str(int(arm in ("multi", "dense"))),
                            BENDER_WPO_UNBOXED_LENGTH="0", BENDER_WPO_UNBOXED_LENGTH_I32="0",
                            BENDER_NATIVE_EXECUTORS="1", CC=str(out / "record-cc"),
                            PAIR_COUNT_CC_TRACE=str(out / f"{arm}.compiler-argv"))
            if dense:
                settings[DENSE_SWITCH] = str(int(arm == "dense"))
        plan[arm] = dict(argv=argv, settings=settings, disassemble=tool_command(objdump, arm))
    return plan


def manifest_file(arm):
    return f"{arm}-native/native-executors.txt"


def probe_source(arm):
    return f"{arm}-probe.native.c"


def probe_plan(arm, timed, objdump, out):
    plan = probe_build(f"{arm}-probe", timed, objdump, out)
    argv = plan["argv"]
    argv[argv.index(str(out / generated_files(arm)[1]))] = str(out / probe_source(arm))
    return plan


def image_files(arm):
    if arm.endswith("-probe"):
        return (*build_files(arm), probe_source(arm.removesuffix("-probe")))
    return build_files(arm) if arm == "c" else (*build_files(arm), manifest_file(arm))


def run_groups(dense=False):
    arms, probes = panel_arms(dense)
    yield "warm", [(n, arm) for n in SIZES for arm in arms]
    for block, order in enumerate(orders(dense), 1):
        yield f"block-{block}", order
    yield "probe", [(n, arm) for n in SIZES for arm in probes]


def run_files(group, arm, n):
    stem = f"{group}-{arm}-{n}"
    return f"{stem}.out", f"{stem}.err"


def artifact_names(dense=False):
    arms, probes = panel_arms(dense)
    yield from CANONICAL
    for arm in (*arms, *probes):
        yield from image_files(arm)
    for group, order in run_groups(dense):
        for n, arm in order:
            yield from run_files(group, arm, n)


def generated_sites(arm, source, manifest, dense=False):
    """Identify boxed call PCs and their successful retire points in stock native C."""
    markers = {**MARKERS, "dense": DENSE_MARKER} if dense else MARKERS
    if dense and arm != "dense":
        require(DENSE_MARKER not in source, f"{arm}: dense marker with switch disabled")
    names = dict(re.findall(rb"^([0-9]+) (.+)$", manifest, re.M))
    pieces = source.split(SHARED_MARKER)
    sites = []
    caller = None
    for index, (prefix, fragment) in enumerate(zip(pieces, pieces[1:])):
        for match in CALLER.finditer(prefix):
            caller = match[1]
        block, boundary, fallback = fragment.partition(b"NX_BOUNDARY(")
        call = re.findall(rb"\bif \((nx_wpo_unboxed_([0-9]+))\(", block)
        retire = re.findall(rb"NX_RETIRE\(([0-9]+)\); NX_WPO_LENGTH_HIT\(\);", block)
        require(caller and boundary and len(call) == len(retire) == 1
                and fallback.startswith(retire[0] + b");"),
                f"{arm}: malformed shared-array call site")
        features = {key: marker in block for key, marker in markers.items()}
        require(features["write"] == (b"NX_WPO_WRITE_HIT();" in block)
                and (not features["multi"] or features["write"]), f"{arm}: inconsistent writer markers")
        callee_id = call[0][1]
        sites.append(dict(index=index, caller=caller.decode(), callee=call[0][0].decode(),
                          caller_name=names.get(caller[3:], b"").decode(),
                          callee_name=names.get(callee_id, b"").decode(),
                          pc=int(retire[0]), **features))
    for feature, marker in markers.items():
        require(source.count(marker) == sum(site[feature] for site in sites),
                f"{arm}: {feature} marker outside a shared-array call")
    require(source.count(b"NX_WPO_LENGTH_HIT();") == len(sites)
            and source.count(b"NX_WPO_WRITE_HIT();") == sum(site["write"] for site in sites),
            f"{arm}: unexpected legacy length/write sites")
    require(not sites or arm != "wpo", f"{arm}: shared-array calls with switch disabled")
    require(arm in ("multi", "dense") or not any(site["multi"] for site in sites),
            f"{arm}: multi-writer switch disabled")
    return sites


def instrument(source, sites):
    """Count successful commits by site in the untimed copy; retain the stock totals."""
    if not sites:
        return source
    pieces = source.split(SHARED_MARKER)
    for index, site in enumerate(sites, 1):
        hit = b"NX_WPO_LENGTH_HIT();"
        addition = f" ++nbody_site_hits[{site['index']}];".encode()
        pieces[index] = pieces[index].replace(hit, hit + addition, 1)
    declaration = f"static BENDER_THREAD_LOCAL uint64_t nbody_site_hits[{len(sites)}];\n".encode()
    include = b"#include <inttypes.h>\n"
    require(include in pieces[0], "missing native C include for probe declaration")
    pieces[0] = pieces[0].replace(include, include + declaration, 1)
    report = b"""
static void __attribute__((destructor)) nbody_site_report(void) {
  for (unsigned i = 0; i < sizeof(nbody_site_hits) / sizeof(nbody_site_hits[0]); ++i)
    fprintf(stderr, "nbody-site %u=%" PRIu64 "\\n", i, nbody_site_hits[i]);
}
"""
    return SHARED_MARKER.join(pieces) + b"\n" + report


def linked_edges(arm, image, text, sites):
    """Find direct AArch64 call addresses in the named linked caller bodies."""
    require(len(image) >= 32 and image[:8] == bytes.fromhex("cffaedfe0c000001")
            and image[12:16] == b"\x02\x00\x00\x00", f"{arm}: expected ARM64 Mach-O executable")
    require(re.search(rb"^" + arm.encode() + rb":[ \t]+file format mach-o arm64$", text, re.M),
            f"{arm}: expected linked ARM64 disassembly")
    _, section, text = text.partition(b"Disassembly of section __TEXT,__text:\n")
    require(section, f"{arm}: missing ARM64 text section")
    text = text.split(b"\nDisassembly of section ", 1)[0]
    wanted = {b"main", *(site[key].encode() for site in sites for key in ("caller", "callee"))}
    has_probe = bool(sites) and arm.endswith("-probe")
    if has_probe:
        wanted.add(b"nbody_site_report")
    bodies = {}
    labels = list(LABEL.finditer(text))
    for index, label in enumerate(labels):
        symbol = label[2].removeprefix(b"_")
        require(symbol != b"nbody_site_report" or has_probe, f"{arm}: unexpected linked probe")
        if symbol not in wanted:
            continue
        require(symbol not in bodies, f"{arm}: ambiguous linked symbol {symbol!r}")
        end = labels[index + 1].start() if index + 1 < len(labels) else len(text)
        instructions = INSN.findall(text, label.end(), end)
        require(instructions and int(instructions[0][0], 16) == int(label[1], 16),
                f"{arm}: missing linked body for {symbol!r}")
        bodies[symbol] = (int(label[1], 16), instructions)
    require(b"main" in bodies, f"{arm}: missing linked main")
    require(not has_probe or b"nbody_site_report" in bodies, f"{arm}: missing linked probe reporter")
    edges = []
    for site in sites:
        caller = bodies.get(site["caller"].encode())
        callee = bodies.get(site["callee"].encode())
        calls = []
        if caller and callee and len(callee[1]) > 1 and callee[1][0][1] != b"ret":
            for address, mnemonic, operands in caller[1]:
                if mnemonic == b"bl" and (target := BRANCH.match(operands)) and int(target[1], 16) == callee[0]:
                    calls.append(address.decode())
        # LLVM can share one machine branch among source PCs in the same caller.
        edges.append(dict(target=f"{callee[0]:x}" if callee else None, calls=calls))
    return edges


def inspect_builds(read, plan, root, out, cc, objdump, dense=False):
    arms, probes = panel_arms(dense)
    sites = {"c": []}
    for arm in arms[:-1]:
        source = read(generated_files(arm)[1])
        sites[arm] = generated_sites(arm, source, read(manifest_file(arm)), dense)
        trace = check_compile(read(f"{arm}.compiler-argv"), root, out / arm, cc)
        plan[f"{arm}-probe"] = probe_plan(arm, trace, objdump, out)
        require(read(probe_source(arm)) == instrument(source, sites[arm]), f"{arm}: unexpected probe source")
    links = {arm: linked_edges(arm, read(arm), read(f"{arm}.disassembly"), sites[arm.removesuffix("-probe")])
             for arm in (*arms, *probes)}
    return sites, links


def check_output(stdout, stderr, exit_code, arm, n, expected, sites):
    label = f"{arm} N={n}"
    require(type(exit_code) is int and exit_code == 0 and stdout == expected, f"{label}: canonical stdout or exit mismatch")
    lines = stderr.splitlines(keepends=True)
    if arm != "c" and lines and re.fullmatch(REGISTRATION, lines[0]):
        lines.pop(0)
    if not arm.endswith("-probe"):
        require(not lines, f"{label}: unexpected uninstrumented stderr")
        return {}

    stock = {}
    hits = {}
    for line in lines:
        site = re.fullmatch(rb"nbody-site (0|[1-9][0-9]*)=(0|[1-9][0-9]{0,19})\n", line)
        if site:
            index, count = map(int, site.groups())
            require(index < len(sites) and index not in hits, f"{label}: unexpected or duplicate site {index}")
            hits[index] = count
            continue
        row = next((match for pattern in STOCK_ROWS
                    if (match := re.fullmatch(rb"wpo-unboxed " + pattern + rb"\n", line))), None)
        require(row, f"{label}: malformed probe stderr: {line!r}")
        for name, count in zip(row.groups()[::2], row.groups()[1::2]):
            require(name not in stock, f"{label}: duplicate stock probe counter {name!r}")
            stock[name] = int(count)
    require(hits.keys() == set(range(len(sites))), f"{label}: missing per-site counters")
    length, writes = stock.get(b"length", 0), stock.get(b"write", 0)
    require(length == sum(hits.values()) and writes == sum(hits[s["index"]] for s in sites if s["write"]),
            f"{label}: per-site counters disagree with stock commit totals")
    return dict(length_hits=length, write_commits=writes, site_hits=[hits[i] for i in range(len(sites))])


def coverage(arm, sites, timed, probe, hits, dense=False):
    result = {}
    for feature in DENSE_FEATURES if dense else FEATURES:
        if feature == "advance":
            indices = [i for i, site in enumerate(sites) if site["callee_name"] == "advance"]
        elif feature == "dense":
            indices = [i for i, site in enumerate(sites) if site["dense"] and site["callee_name"] == "advance"]
        else:
            indices = [i for i, site in enumerate(sites) if feature == "shared" or site[feature]]
        linked = [i for i in indices if timed[i]["calls"] and probe[i]["calls"]]
        # Credit dense commits only at sites linked in both images. AI-authored by OpenAI GPT-6.2 Sol Fast.
        commits = sum(hits[i] for i in (linked if feature == "dense" else indices))
        if arm == "wpo" or (arm == "math" and feature == "multi") or (feature == "dense" and arm != "dense"):
            status = "disabled"
        elif feature == "advance" and any(not site["callee_name"] for site in sites):
            status = "identity-gap"
        elif not indices:
            status = "no-emission"
        elif feature == "dense" and commits:
            status = "hit"
        elif len(linked) < len(indices):
            status = "link-gap"
        else:
            status = "hit" if commits else "no-hit"
        result[feature] = dict(sites=len(indices), linked_sites=len(linked), commits=commits, status=status)
    return result


def summarize(groups, sites, links, dense=False):
    arms, _ = panel_arms(dense)
    comparisons = DENSE_COMPARISONS if dense else COMPARISONS
    medians, paired, evidence = {}, {}, {}
    blocks = [group["runs"] for name, group in groups.items() if name.startswith("block-")]
    for n in SIZES:
        rows = transfer.panel_blocks(blocks, n)
        medians[str(n)] = {arm: statistics.median(row[arm] for row in rows) for arm in arms}
        paired[str(n)] = {
            f"{arm}_vs_{base}": dict(wins=sum(row[arm] < row[base] for row in rows),
                                     median_ratio=statistics.median(row[arm] / row[base] for row in rows))
            for arm, base in comparisons
        }
        evidence[str(n)] = {}
        for run in groups["probe"]["runs"]:
            if run["n"] == n:
                probe = run["arm"]
                arm = probe.removesuffix("-probe")
                counts = coverage(arm, sites[arm], links[arm], links[probe], run["site_hits"], dense)
                if arm == "dense":
                    status = counts["dense"]["status"]
                    require(status == "hit",
                            f"dense N={n}: expected linked dense advance with positive probe commits ({status})")
                evidence[str(n)][arm] = counts
    return dict(median_ms=medians, paired=paired, coverage=evidence)


def check_receipts(read, files, groups, sites, dense=False):
    fields(groups, (group for group, _ in run_groups(dense)), "run groups")
    for group, order in run_groups(dense):
        timed = group.startswith("block-")
        data = groups[group]
        fields(data, ("load_before", "load_after", "runs") if timed else ("runs",), group)
        if timed:
            for key in ("load_before", "load_after"):
                load = data[key]
                require(isinstance(load, list) and len(load) == 3 and
                        all(type(value) in (int, float) and 0 <= value < math.inf for value in load),
                        f"{group}: invalid {key}")
        require(isinstance(data["runs"], list) and len(data["runs"]) == len(order), f"{group}: incomplete launches")
        for run, (n, arm) in zip(data["runs"], order):
            out, err = (read(name) for name in run_files(group, arm, n))
            identity = receipt(arm, n, files)
            metrics = ("elapsed_ms",) if timed else ()
            if arm.endswith("-probe"):
                metrics = ("length_hits", "write_commits", "site_hits")
            fields(run, (*identity, "exit", *metrics), group)
            require(all(same_record(run[key], value) for key, value in identity.items()), f"{group}: wrong launch")
            counts = check_output(out, err, run["exit"], arm, n, read(f"nbody.{n}.out"),
                                  sites[arm.removesuffix("-probe")])
            require(all(same_record(run[key], value) for key, value in counts.items()), f"{group}: wrong probe totals")
            if timed:
                require(positive_ms(run["elapsed_ms"]), f"{group}: invalid elapsed ms")


def receipt(arm, n, files):
    return dict(arm=arm, n=n, argv=[f"./{arm}", str(n)], binary=files[arm])


def verify_report(directory, report, dense=False):
    fields(report, ("schema", "revision", "version", "platform", "root", "out", "cc", "objdump", "settings",
                    "toolchain", "files", "builds", "sites", "links", "groups", "median_ms", "paired", "coverage"),
           "results.json")
    schemas = (DENSE_SCHEMA,) if dense else (SCHEMA, DENSE_SCHEMA)
    require(report["schema"] in schemas, "wrong N-body array math schema")
    dense = report["schema"] == DENSE_SCHEMA
    arms, probes = panel_arms(dense)
    revision, version = report["revision"], report["version"]
    require(matches(revision, r"[0-9a-f]{40}") and matches(version, r"[^\r\n]+-[0-9a-f]{4,40}")
            and revision.startswith(version.rsplit("-", 1)[1]), "inconsistent Bender revision/version")
    require(matches(report["platform"], r"[^\r\n]+"), "missing capture platform")
    root, out = (original_path(report[key], key) for key in ("root", "out"))
    require(not out.is_relative_to(root), "expected capture outside the checkout")
    cc, objdump = (str(original_path(report[key], key)) for key in ("cc", "objdump"))
    require(report["settings"] == common_settings(root, out, cc), "unexpected common settings")
    fields(report["toolchain"], transfer.TOOLCHAIN, "toolchain")
    for name, digest in report["toolchain"].items():
        hash_value(digest, name)
    files = report["files"]
    fields(files, artifact_names(dense), "artifact hashes")

    def read(name):
        raw = artifact(directory, name)
        require(sha256(raw) == files[name], f"SHA-256 mismatch: {name}")
        return raw

    for name, (_, digest) in CANONICAL.items():
        require(sha256(read(name)) == digest, f"noncanonical N-body artifact: {name}")
    for arm in (*arms, *probes):
        for name in image_files(arm):
            read(name)
    plan = build_plan(root, out, cc, objdump, dense)
    sites, links = inspect_builds(read, plan, root, out, cc, objdump, dense)
    require(report["builds"] == plan, "unexpected build commands or settings")
    require(same_record(report["sites"], sites) and same_record(report["links"], links),
            "recorded call evidence disagrees with generated C or linked branches")
    check_receipts(read, files, report["groups"], sites, dense)
    for key, value in summarize(report["groups"], sites, links, dense).items():
        require(same_record(report[key], value), f"{key} disagrees with retained runs")
    return report


def verify(directory, dense=False):
    require(not directory.is_symlink(), "linked capture directory")
    report = json.loads(artifact(directory, "results.json"), object_pairs_hook=unique_object)
    return verify_report(directory, report, dense)


def measure(out, dense=False):
    def revision():
        require(not subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT), "use a clean checkout")
        return subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()

    arms, probes = panel_arms(dense)
    require(platform.system() == "Darwin" and platform.machine() == "arm64", "capture requires macOS ARM64")
    require(not out.exists() and not out.is_symlink() and not out.is_relative_to(ROOT),
            f"--out must be fresh and outside the checkout: {out}")
    commit, toolchain = revision(), transfer.toolchain_hashes()
    root, out, cc, objdump = command_paths(ROOT, out)
    settings = common_settings(root, out, cc)
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_", "CCC_", "PAIR_COUNT_"))}
    env.update(settings)
    (out / "cache").mkdir(parents=True)
    files = {}

    def run(argv, extra=None):
        return subprocess.run(argv, cwd=out, env={**env, **(extra or {})}, stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=TIMEOUT)

    def retain(name, raw):
        (out / name).write_bytes(raw)
        files[name] = sha256(raw)

    for name, (path, digest) in CANONICAL.items():
        raw = (GAME / path).read_bytes()
        require(sha256(raw) == digest, f"noncanonical N-body input: {path}")
        retain(name, raw)
    cli = run([str(root / "build/bender"), "-v"])
    cli.check_returncode()
    version = cli.stdout.decode().strip()
    require(matches(version, r"[^\r\n]+-[0-9a-f]{4,40}") and commit.startswith(version.rsplit("-", 1)[1]),
            "Bender build does not match checkout revision")
    record_compiler(out / "record-cc", cc)
    plan = build_plan(root, out, cc, objdump, dense)

    def read(name):
        return artifact(out, name)

    for arm in (*arms, *probes):
        if arm in probes:
            parent = arm.removesuffix("-probe")
            source = read(generated_files(parent)[1])
            active = generated_sites(parent, source, read(manifest_file(parent)), dense)
            retain(probe_source(parent), instrument(source, active))
            timed = check_compile(read(f"{parent}.compiler-argv"), root, out / parent, cc)
            plan[arm] = probe_plan(parent, timed, objdump, out)
        command = plan[arm]
        built = run(command["argv"], command["settings"])
        retain(f"{arm}.log", built.stdout + built.stderr)
        require(built.returncode == 0, f"{arm}: build failed, see {out / (arm + '.log')}")
        disassembly = run(command["disassemble"])
        disassembly.check_returncode()
        retain(f"{arm}.disassembly", disassembly.stdout)
        for name in image_files(arm):
            files[name] = sha256(read(name))
    sites, links = inspect_builds(read, plan, root, out, cc, objdump, dense)

    def launch(group, n, arm, timed):
        info = receipt(arm, n, files)
        if timed:
            start = time.perf_counter_ns()
        result = run(info["argv"])
        if timed:
            info["elapsed_ms"] = (time.perf_counter_ns() - start) / 1e6
        info["exit"] = result.returncode
        output, errors = run_files(group, arm, n)
        retain(output, result.stdout)
        retain(errors, result.stderr)
        return dict(info, **check_output(result.stdout, result.stderr, result.returncode, arm, n,
                                         read(f"nbody.{n}.out"), sites[arm.removesuffix("-probe")]))

    groups = {}
    for group, order in run_groups(dense):
        timed = group.startswith("block-")
        data = {}
        if timed:
            data["load_before"] = list(os.getloadavg())
        data["runs"] = [launch(group, n, arm, timed) for n, arm in order]
        if timed:
            data["load_after"] = list(os.getloadavg())
        groups[group] = data
    require(revision() == commit and transfer.toolchain_hashes() == toolchain,
            "checkout or Bender build changed during capture")
    report = dict(schema=DENSE_SCHEMA if dense else SCHEMA, revision=commit, version=version,
                  platform=platform.platform(), root=str(root), out=str(out), cc=cc, objdump=objdump,
                  settings=settings, toolchain=toolchain,
                  files=files, builds=plan, sites=sites, links=links, groups=groups,
                  **summarize(groups, sites, links, dense))
    verify_report(out, report)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report


def export_csv(report, destination):
    dense = report["schema"] == DENSE_SCHEMA
    arms, _ = panel_arms(dense)
    features = DENSE_FEATURES if dense else FEATURES
    with destination.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        metrics = ("sites", "linked_sites", "commits", "status")
        loads = ("load_before", "load_after")
        writer.writerow(("revision", "platform", "block", "position", "n", "arm", "elapsed_ms", "median_ms",
                         "binary_sha256", *(f"{key}_{window}m" for key in loads for window in (1, 5, 15)),
                         *(f"{feature}_{key}" for feature in features for key in metrics)))
        for block, order in enumerate(orders(dense), 1):
            data = report["groups"][f"block-{block}"]
            for position, (run, (n, arm)) in enumerate(zip(data["runs"], order)):
                evidence = report["coverage"][str(n)].get(arm, {})
                writer.writerow((report["revision"], report["platform"], block, position % len(arms) + 1, n, LABELS[arm],
                                 run["elapsed_ms"], report["median_ms"][str(n)][arm], run["binary"],
                                 *(value for key in loads for value in data[key]),
                                 *(evidence.get(feature, {}).get(key) for feature in features for key in metrics)))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", type=Path, help="capture into a fresh directory outside the checkout")
    mode.add_argument("--verify", type=Path, help="verify a retained capture offline")
    parser.add_argument("--dense", action="store_true",
                        help="compare WPO, WPO+math+multi, WPO+math+multi+dense and C; "
                             "require a dense report on verification")
    parser.add_argument("--csv", type=Path, help="export verified timed samples to a new CSV")
    args = parser.parse_args(argv)
    if args.csv is not None and args.verify is None:
        parser.error("--csv requires --verify")
    try:
        report = (measure(args.out.parent.resolve() / args.out.name, args.dense)
                  if args.out else verify(args.verify, args.dense))
        if args.csv is not None:
            export_csv(report, args.csv)
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    print(json.dumps({key: report[key] for key in ("median_ms", "paired", "coverage")}, indent=2))


if __name__ == "__main__":
    main()
