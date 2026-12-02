"""AI-authored build and matrix-only verification; never runs the full suite."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).absolute().parent
REPO = HERE.parents[2]
SUITE = REPO / "bench/micro/upstream/bender/perf.ben"
ARMS = ("baseline", "candidate")
ARCHIVE_SHA256 = "978099793d344714edf57f34606e2645897dcf14271c9cc4e6a1b5d22058060c"
CC = "/usr/bin/cc"
SETTINGS = {
    "BENDER_TOOLS": str(REPO / "tools"),
    "BENDER_NATIVE_EXECUTORS": "1",
    "BENDER_NATIVE_SCALAR_STRIPS": "1",
    "BENDER_NO_PROFILE": "1",
    "BENDER_TIMESLICE": "1",
}
PROBE_SETTINGS = {**SETTINGS, "BENDER_ROOT_TURN_REUSE": "1"}
TARGETS = {14: "matmul!", 15: "gram!", 19: "randmatstat"}
FIELDS = ("entries", "backedges", "fallbacks", "ops", "exits", "continuations")


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def output(*cmd):
    return subprocess.check_output(cmd, cwd=REPO, text=True).strip()


def run(cmd, settings, log, stdout=None):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("BENDER_", "JANET_"))}
    with log.open("w") as f:
        subprocess.run(cmd, cwd=REPO, env={**env, **settings},
                       stdout=f if stdout is None else stdout,
                       stderr=f, check=True)


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"expected one occurrence of {old!r}")
    return text.replace(old, new)


def link_command(binary, image, native, archive):
    return [CC, "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
            "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", image, native,
            archive, "-lm", "-lpthread", "-o", binary]


def harness(source, instrument):
    helpers = source.read_text().split("matrix helpers ---\n", 1)[1]
    helpers = re.split(r"^# -+ matrix multiply BLAS --$", helpers, maxsplit=1, flags=re.M)[0]
    if instrument:
        helpers = replace_once(helpers, "  tr)\n", """\
  (matrix-index-record "trace.g" g)
  (matrix-index-record "trace.g2" g2)
  (matrix-index-record "trace.g4" g4)
  tr)
""")
        helpers = replace_once(helpers, """\
    (put w it (trace4 (gram! (array/new-filled 100 0.0) Q 10 10) 10)))
  (/ (sample-std v) (mean v)))
""", """\
    (put w it (trace4 (gram! (array/new-filled 100 0.0) Q 10 10) 10))
    (matrix-index-record "trial.a" a)
    (matrix-index-record "trial.b" b)
    (matrix-index-record "trial.c" c)
    (matrix-index-record "trial.d" d)
    (matrix-index-record "trial.P" P)
    (matrix-index-record "trial.Q" Q))
  (matrix-index-record "stats.v" v)
  (matrix-index-record "stats.w" w)
  (matrix-index-record "stats.rng-state" st)
  (matrix-index-record "stats.next-uniform" [(math/rng-uniform rng)])
  (def sd (sample-std v))
  (def mu (mean v))
  (matrix-index-record "stats.std-mean" [sd mu])
  (/ sd mu))
""")
    return replace_once((HERE / "exact.ben").read_text(), "# MATRIX_HELPERS\n", helpers)


def parse_trace(path):
    with path.open("rb") as f:
        while line := f.readline():
            label, n = line.decode("ascii").split()
            bits = f.read(8 * int(n))
            if len(bits) != 8 * int(n):
                raise ValueError(f"{path}: truncated at {label}")
            yield label, bits


def read_counters(stdout, log):
    lines = stdout.read_text().splitlines()
    if "registry 17" not in lines or "native_init: available 17 frame executors" not in log.read_text():
        raise ValueError(f"{log}: native registry did not initialize")
    return {
        int(cols[1]): dict(zip(FIELDS, map(int, cols[2:]), strict=True))
        for cols in (line.split() for line in lines if line.startswith("executor "))
    }


def check_counters(counters, ids):
    for id_ in ids:
        base, cand = (counters[arm][id_] for arm in ARMS)
        for key in set(FIELDS) - {"ops"}:
            if base[key] != cand[key]:
                raise ValueError(f"executor {id_}: {key} differs: {base[key]} vs {cand[key]}")
        if not (base["entries"] > 0 and base["backedges"] > 0 and base["ops"] > cand["ops"] > 0):
            raise ValueError(f"executor {id_}: missing active or reduced native work")


def verify_exact(root, vm, sources):
    recordings = {}
    counters = {}
    for instrument in (False, True):
        case = "intermediates" if instrument else "exact"
        for arm, source in sources.items():
            code = harness(source, instrument)
            script = root / f"{arm}.{case}.ben"
            script.write_text(code)
            for mode in ("vm", "native"):
                log = root / f"{arm}.{case}.{mode}.log"
                binary = vm if mode == "vm" else root / arm
                data = root / f"{arm}.{case}.{mode}.bin"
                settings = {**PROBE_SETTINGS, "BENDER_MATRIX_INDEX_OUTPUT": str(data)}
                if mode == "native":
                    tail = "" if instrument else (HERE / "counters.ben").read_text()
                    with log.with_suffix(".out").open("w") as stdout:
                        run([binary, "-e", code + tail], settings, log, stdout=stdout)
                else:
                    run([binary, script], settings, log)
                recordings[arm, case, mode] = data
                if mode == "native" and not instrument:
                    counters[arm] = read_counters(log.with_suffix(".out"), log)
    matches = {}
    for case in ("exact", "intermediates"):
        traces = [p for (_, c, _), p in recordings.items() if case == c]
        ref = traces[0]
        parsed = list(parse_trace(ref))
        if not parsed:
            raise ValueError(f"{ref}: empty trace")
        for cur in traces[1:]:
            if ref.read_bytes() != cur.read_bytes():
                for i, (a, b) in enumerate(zip(parsed, parse_trace(cur), strict=True)):
                    if a != b:
                        raise ValueError(f"{ref.name} vs {cur.name}: first mismatch at record {i} ({a[0]} vs {b[0]})")
                raise ValueError(f"{ref.name} vs {cur.name}: differing trace bytes")
        matches[case] = {
            "sha256": sha(ref), "records": len(parsed), "values": sum(len(b) // 8 for _, b in parsed),
            "bytes": ref.stat().st_size, "files": [p.name for p in traces],
        }
    # -e attaches exact cached matches, but does not run mkimage's explicit
    # registrations. It exercises the two product executors from each binary.
    check_counters(counters, (14, 15))
    return {"settings": PROBE_SETTINGS, "exactness": matches, "executor_counters": counters}


def verify_image_driver(root, vm, archive, sources):
    """Reuse actual native.c, changing only the bytecode image's call to main."""
    results = {}
    matrix_driver = '\n(printf "check,%.17g" (randmatstat 2))\n' + (HERE / "counters.ben").read_text()
    for arm, source in sources.items():
        binary = root / f"{arm}-driver"
        driver = binary.with_suffix(".ben")
        image = binary.with_suffix(".c")
        native = root / f"{arm}-native"
        driver.write_text(replace_once(source.read_text(), "\n(main)\n", matrix_driver + "\n"))
        emit = [vm, REPO / "tools/mkimage.ben", driver, "--native", native / "native-names.txt", image]
        link = link_command(binary, image, native / "native.c", archive)
        run(emit, SETTINGS, binary.with_suffix(".build.log"))
        run(link, SETTINGS, binary.with_suffix(".link.log"))
        stdout, log = (binary.with_suffix(s) for s in (".out", ".err"))
        with stdout.open("w") as f:
            run([binary], PROBE_SETTINGS, log, stdout=f)
        results[arm] = {
            "check": next(s for s in stdout.read_text().splitlines() if s.startswith("check,")),
            "executor_counters": read_counters(stdout, log),
            "emit": list(map(str, emit)), "link": list(map(str, link)),
            "sha256": {p.name: sha(p) for p in (driver, image, binary)},
        }
    if results["baseline"]["check"] != results["candidate"]["check"]:
        raise ValueError("two-trial image driver result mismatch")
    check_counters({arm: row["executor_counters"] for arm, row in results.items()}, TARGETS)
    return results


def inspect_native(root):
    manifests = {}
    sites = {}
    unchanged = {}
    blocks = r"(?sm)^static BENDER_THREAD_LOCAL uint64_t nx_(14|15|19)_entries.*?^static const BenderNativeCode nx_\1_code = [^\n]+$"
    names = ("NX_EDGE();", "bender_native_poll(1)",
             "bender_native_core_predicate_polled(", "case BENDER_ARRAY:",
             "NX_ARRAY_PUT(")
    for arm in ARMS:
        directory = root / f"{arm}-native"
        image = (root / f"{arm}.c").read_text()
        native = (directory / "native.c").read_text()
        unchanged[arm], n = re.subn(blocks, lambda m: f"<executor {m[1]}>", native)
        if n != len(TARGETS) or "Unboxed scalar strip" not in native:
            raise ValueError(f"{arm}: missing expected executor blocks or scalar strip")
        manifests[arm] = (directory / "native-executors.txt").read_text().splitlines()
        if len(manifests[arm]) != 17 or "      native_init(env);" not in image:
            raise ValueError(f"{arm}: missing native init or manifest entries")
        if not re.search(r"\bt _nx_14$", output("nm", root / arm), re.M):
            raise ValueError(f"{arm}: missing linked executor")
        sites[arm] = {}
        for id_, name in TARGETS.items():
            if f"{id_} {name}" not in manifests[arm] or f"bender_native_registry_add(&nx_{id_}_code)" not in native:
                raise ValueError(f"{arm}: missing registration for {name}")
            start = native.index(f"static BenderNativeStep nx_{id_}(")
            end = native.index(f"static const BenderNativeCode nx_{id_}_code", start)
            body = native[start:end]
            sites[arm][name] = {s: body.count(s) for s in names}
    if manifests["baseline"] != manifests["candidate"] or sites["baseline"] != sites["candidate"]:
        raise ValueError("changed executor list or static poll/access sites")
    if unchanged["baseline"] != unchanged["candidate"]:
        raise ValueError("emitted native C changed outside the three matrix-statistics executors")
    return {"manifest": manifests["baseline"], "static_sites": sites["baseline"],
            "unchanged_native_c_outside_matrix_statistics": True}


def build(root, integration, existing):
    vm, archive = (integration / name for name in ("opt-vm", "opt.a"))
    if sha(archive) != ARCHIVE_SHA256:
        raise ValueError(f"{archive}: hash does not match integrated driver receipt")
    if not existing:
        root.mkdir(mode=0o700, parents=True, exist_ok=False)
    sources = dict(baseline=SUITE, candidate=root / "perf.ben")
    patch = ["patch", "-f", "-F", "0", "-s", "-o", sources["candidate"], SUITE, HERE / "index.patch"]
    if not existing:
        run(patch, {}, root / "patch.log")
    initial = {arm: sha(src) for arm, src in sources.items()}
    builds = {}
    for arm, src in sources.items():
        binary = root / arm
        image = root / f"{arm}.c"
        native = root / f"{arm}-native/native.c"
        emit = [vm, "--aot", src, "--native", "--no-auto-pgo", "-c", "-o", binary]
        link = link_command(binary, image, native, archive)
        if not existing:
            run(emit, SETTINGS, root / f"{arm}.build.log")
            run(link, SETTINGS, root / f"{arm}.link.log")
        builds[arm] = {
            "emit": list(map(str, emit)), "link": list(map(str, link)),
            "sha256": {p.name: sha(p) for p in (binary, image, native)},
        }
    if initial != {arm: sha(src) for arm, src in sources.items()}:
        raise ValueError("source changed during build")
    if sha(archive) != ARCHIVE_SHA256:
        raise ValueError("runtime archive changed during build")
    tool_inputs = sorted([*(REPO / "tools").glob("*.ben"), *(REPO / "tools").glob("*.h"),
                          *(REPO / "tools").glob("*.c"), *(REPO / "src/include").glob("*.h")])
    receipt = {
        "authorship": "AI-authored matrix index screen under user direction",
        "cwd": str(REPO), "revision_at_receipt": output("git", "rev-parse", "HEAD"),
        "compiler": output(CC, "--version"), "settings": SETTINGS,
        "patch": list(map(str, patch)), "archive_sha256": ARCHIVE_SHA256,
        "input_sha256": {str(p): sha(p) for p in [*sources.values(), archive, vm, Path(CC),
                                                  REPO / "build/bender.h", HERE / "index.patch",
                                                  HERE / "build.py", HERE / "exact.ben",
                                                  HERE / "counters.ben", *tool_inputs]},
        "builds": builds,
        "native": inspect_native(root),
    }
    (root / "build.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(f"Full-suite binaries ready: {root / 'baseline'} and {root / 'candidate'}", flush=True)
    receipt["probe"] = verify_exact(root, vm, sources)
    receipt["image_driver"] = verify_image_driver(root, vm, archive, sources)
    (root / "build.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print("Matrix-only exactness and active executors verified.")


if __name__ == "__main__":
    temp = Path(os.environ["TMPDIR"]) / "opencode"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", nargs="?", type=Path, default=temp / "suite-index-screen-v1")
    parser.add_argument("--integration", type=Path, default=temp / "pi-integrated.8lrdcpXy")
    parser.add_argument("--verify-existing", action="store_true", help="preserve and verify binaries already in out")
    args = parser.parse_args()
    build(args.out.absolute(), args.integration.absolute(), args.verify_existing)
