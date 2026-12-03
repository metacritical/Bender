"""AI-authored live vs prelinked coverage screen, trusted vendored suite only."""
import argparse
import json
import os
from pathlib import Path
import runpy
from statistics import median
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(ROOT / "bench/micro/aot-parity"))
from panel import checked_rows
from panel_build import SETTINGS, SUITE, sha


def run(out):
    out.mkdir(parents=True, exist_ok=False, mode=0o700)
    pkg = ROOT / "build/desktop-jit"
    inc = pkg / "include"
    cli = runpy.run_path(str(ROOT / "build/bender-jit"))
    oracle = json.loads((ROOT / "bench/micro/aot-parity/array-scan/ordinary-panel.json").read_text())["checks"]
    text = SUITE.read_text()
    end = "(main)\n(os/exit 0)"
    assert text.count(end) == 1
    fixture = out / "fixture.ben"
    fixture.write_text("(do\n" + text.replace(end, "[mandel pisum main]") + ")\n")
    cc = "/usr/bin/clang"
    flags = ["-std=c99", "-fno-fast-math", "-ffp-contract=off", "-fwrapv", "-fno-math-errno",
             "-fno-trapping-math", "-fPIC", "-fvisibility=hidden", "-I", inc]
    host = [cc, "-O2", *flags, "-DBENDER_NATIVE_EXECUTORS", "-I", ROOT / "src/core",
            HERE / "host.c", pkg / "runtime.o", "-Wl,-export_dynamic", "-lm", "-lpthread"]
    subprocess.run([*host, "-o", out / "host"], check=True)
    env = {**os.environ, **SETTINGS, "SUITE_FIXTURE": str(fixture), "BENDER_LANES": "0"}
    for key in list(env):
        if key.startswith(("BENDER_", "JANET_")) and key not in SETTINGS and key != "BENDER_LANES":
            del env[key]
    # Preserve adapter admission: no TVec region in either version of the unit.
    env.pop("BENDER_NATIVE_TVEC")

    def launch(arm, label, *, check=False):
        with tempfile.TemporaryDirectory(prefix="units-", dir=out) as d:
            job = Path(d)
            images = [job / f"{i}.dylib" for i in range(2)]
            exe = out / ("linked-host" if arm == "linked" else "host")
            opts = dict(env)
            dest = job / "print.bin"
            if check:
                opts["BENDER_MICRO_CHECK_FILE"] = str(dest)
            with (out / f"{label}.err").open("wb") as log, subprocess.Popen(
                [exe, arm, *images], cwd=pkg, env=opts, stdin=subprocess.PIPE,
                stdout=subprocess.PIPE, stderr=log) as p:
                lines, costs = [], []
                try:
                    for line in p.stdout:
                        if line.startswith(b"compile "):
                            assert arm == "live" and len(costs) < 2
                            size = int(line.split()[1])
                            assert 0 < size <= 256 * 1024
                            body = p.stdout.read(size)
                            assert len(body) == size
                            unit = body + cli["EXPORT"]
                            c = out / f"unit{len(costs)}.c"
                            if c.exists():
                                assert c.read_bytes() == unit
                            else:
                                c.write_bytes(unit)
                            start = time.monotonic()
                            image = cli["compile_unit"](unit, job, inc)
                            os.link(image, images[len(costs)])
                            costs.append((time.monotonic() - start) * 1000)
                            p.stdin.write(b"ready\n")
                            p.stdin.flush()
                        else:
                            lines.append(line.decode())
                finally:
                    p.stdin.close()
                    if sys.exc_info()[0]:
                        p.kill()
                assert p.wait(timeout=30) == 0, (out / f"{label}.err").read_text()
            assert len(costs) == (1 if arm == "live" else 0)
            raw = "".join(lines)
            (out / f"{label}.stdout").write_text(raw)
            before, after = raw.split("completed_interpreted_suite\nmeasured_suite\n")
            work = [list(map(int, l.split(",")[1:])) for l in after.splitlines() if l.startswith("work,")]
            values = "\n".join(l for l in after.splitlines() if not l.startswith("work,"))
            if check:
                for section in (before, values):
                    assert checked_rows(arm, section, "check", True) == oracle["values"]
                assert dest.stat().st_size == oracle["print_bytes"] and sha(dest) == oracle["print_sha256"]
            assert len(work) == (0 if arm == "vm" else 1)
            return {"warm_ms": {k: float(v) for k, v in checked_rows(arm, values, "bender", check).items()},
                    "compile_link_ms": costs, "native_work": work}

    launch("live", "emit-check", check=True)
    objs = []
    for i in range(1):
        obj = out / f"unit{i}.o"
        subprocess.run([cc, "-O3", *flags, f"-Ddesktop_jit_unit=suite_unit_{i}",
                        f"-Dbender_jit_executor_unit_v1=suite_get_{i}", "-c", out / f"unit{i}.c",
                        "-o", obj], check=True)
        objs.append(obj)
    subprocess.run([*host, "-DSUITE_LINKED", *objs, "-o", out / "linked-host"], check=True)
    launch("vm", "vm-check", check=True)
    launch("linked", "linked-check", check=True)
    blocks = []
    for i, order in enumerate((("vm", "live", "linked"), ("live", "linked", "vm"), ("linked", "vm", "live"),
                               ("linked", "live", "vm"), ("vm", "linked", "live"), ("live", "vm", "linked"))):
        blocks.append({a: launch(a, f"{i}-{a}") for a in order})
        assert blocks[-1]["live"]["native_work"] == blocks[-1]["linked"]["native_work"]
    summary = {k: {a: median(b[a]["warm_ms"][k] for b in blocks) for a in blocks[0]}
               for k in blocks[0]["vm"]["warm_ms"]}
    receipt = {"authorship": "AI-authored trusted-fixture live JIT comparison", "units": ["mandel"],
               "refused": {"pisum": "live owner refuses a captured environment"},
               "sha256": {p.name: sha(p) for p in [SUITE, fixture, pkg / "runtime.o", out / "host",
                                                   out / "linked-host", out / "unit0.c"]},
               "print_sha256": oracle["print_sha256"], "checks": oracle["values"],
               "blocks": blocks, "summary": summary}
    (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(summary)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    run(p.parse_args().out.resolve())
