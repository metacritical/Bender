"""AI-authored unscored workload-boundary witness for the isolated scheduler."""
import argparse
import json
from pathlib import Path
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
screen = runpy.run_path(str(HERE / "scheduler-turn-screen.py"))
pi = screen["pi"]
suite = runpy.run_path(str(HERE.parent / "vm-pgo/run.py"))


def run(root):
    out = root / "attribution"
    out.mkdir()
    receipt = json.loads((root / "followup/suite.json").read_text())
    binary = root / "followup/candidate"
    if pi["digest"](binary) != receipt["hashes"][str(binary)]:
        raise ValueError("suite image changed")
    src = (root / "fused.c").read_text()
    decl = "static BENDER_THREAD_LOCAL uint64_t pi_turn_restarts;"
    src = screen["once"](src, decl, decl + "\nstatic BENDER_THREAD_LOCAL uint64_t pi_yields;")
    site = "bender_schedule_signal(task.fiber, bender_wrap_nil(), BENDER_SIGNAL_OK);"
    if src.count(site) != 2:
        raise ValueError("expected ordinary and isolated drivers")
    src = src.replace(site, "++pi_yields;\n" + site)
    emit = 'return cfun_io_printf_impl(argc, argv, 1, "out", stdout);'
    src = screen["once"](src, emit, """
    if (argc == 3 && bender_checktype(argv[0], BENDER_STRING)
        && !strcmp((const char *)bender_unwrap_string(argv[0]), "bender,%s,%.6f")
        && bender_checktype(argv[1], BENDER_STRING)) {
        fprintf(stderr,"turn-boundary %s %llu %llu\\n", bender_unwrap_string(argv[1]),
                (unsigned long long)pi_yields, (unsigned long long)pi_turn_restarts);
    }
    """ + emit)
    f, o = out / "count.c", out / "count.o"
    f.write_text(src)
    cc = ["cc", "-O2", "-std=c99", "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS",
          "-DPI_COUNT_TURNS", "-Isrc/include", "-Isrc/conf", "-c", str(f), "-o", str(o)]
    link = receipt["links"]["candidate"][:]
    link[link.index(str(root / "switch.o"))] = str(o)
    link[-1] = str(out / "witness")
    for cmd in (cc, link):
        subprocess.run(cmd, cwd=pi["REPO"], check=True)
    evidence = {"authorship": "AI-authored unscored witness", "units": "between successive suite reports; "
                "six invocations, harness and GC included; first row includes startup",
                "timed_binary_sha256": pi["digest"](binary), "commands": [cc, link], "counts": {},
                "witness_sha256": pi["digest"](link[-1]), "check": {}}
    expected = receipt["checks"]["previous"]
    env = dict(pi["env"](), OMP_NUM_THREADS="1")
    env.pop("PI_FUSE_TURN", None)
    for arm in ("bounce", "fuse"):
        dest = out / (arm + ".txt")
        e = dict(env, BENDER_MICRO_CHECK_FILE=str(dest))
        if arm == "fuse":
            e["PI_FUSE_TURN"] = "1"
        p = subprocess.run([link[-1]], env=e, text=True, capture_output=True, check=True)
        rows = [l.split(",")[1:] for l in p.stdout.splitlines() if l.startswith("check,")]
        check = dict(values=dict(rows), print_sha256=pi["digest"](dest), print_bytes=dest.stat().st_size)
        if len(rows) != 8 or check != expected:
            raise ValueError("witness output mismatch")
        evidence["check"][arm] = check
        counts = {}
        prev_y = prev_r = 0
        for line in p.stderr.splitlines():
            if not line.startswith("turn-boundary "):
                continue
            _, name, y, r = line.split()
            y, r = int(y), int(r)
            dy, dr = y - prev_y, r - prev_r
            if name in counts or not 0 <= dr <= dy or (arm == "bounce" and dr):
                raise ValueError(line)
            counts[name] = {"quantum_requeues": dy, "driver_restarts": dr}
            prev_y, prev_r = y, r
        if tuple(counts) != suite["NAMES"] or (arm == "fuse" and counts["iteration_pi_sum"]["driver_restarts"] < 100000):
            raise ValueError("probe inactive")
        evidence["counts"][arm] = counts
    (out / "counts.json").write_text(json.dumps(evidence, indent=2) + "\n")
    print(evidence["counts"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("isolated_screen", type=Path)
    run(parser.parse_args().isolated_screen.resolve())
