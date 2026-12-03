"""AI-authored companion panel for Fortran and the pure-Java reference."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import subprocess
from refresh import SRC, capture, read_rows

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("primary", type=Path, help="completed refresh.py run directory")
parser.add_argument("out", type=Path, help="new result directory")
args = parser.parse_args()

source = SRC / "fortran/perf.f90"
primary = args.primary.resolve()
from_primary = json.loads((primary / "receipt.json").read_text())
assert from_primary["status"] == "complete"
out = args.out.resolve()
out.mkdir()
env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "JULIA_"))}
env.update(from_primary["environment"])
commands = {k: from_primary["commands"][k] for k in ("bender-native", "julia", "java")}
commands["java-pure"] = {**commands.pop("java")}
commands["java-pure"]["argv"] = [*commands["java-pure"]["argv"][:-1], "PerfPure"]

exe = out / "perf-fortran"
prefix, _, main = source.read_text().partition("\nprogram perf\n")
assert prefix and main
mods, driver = out / "modules.f90", out / "driver.f90"
mods.write_text(prefix + "\n")
driver.write_text("program perf\n" + main)
build = [*from_primary["build_commands"]["fortran"][0]]
build[build.index("-J") + 1] = str(out)
index = build.index(str(source))
build[index:index + 1] = [str(mods), str(driver)]
build[-1] = str(exe)
subprocess.run(build, cwd=out, env=env, check=True)
commands["fortran-split"] = {"argv": [str(exe)], "extra_env": {}}
tags = {"bender-native": "bender", "julia": "julia", "java-pure": "java", "fortran-split": "fortran"}
blocks = []
for i in range(5):
    order = tuple(commands)
    order = order[i % len(order):] + order[:i % len(order)]
    rows = {}
    for name in order:
        command = commands[name]
        sample = capture(command["argv"], {**env, **command["extra_env"]})
        assert sample["status"] == 0, sample["stderr"]
        times = read_rows(sample["stdout"], tags[name])
        if name == "fortran-split":
            assert times["iteration_pi_sum"] > 1.0, sample["stdout"]
        rows[name] = {"process_wall_ms": sample["wall_ms"], "ms": times}
    blocks.append({"order": order, "rows": rows})
meds = {k: {m: median(b["rows"][k]["ms"][m] for b in blocks) for m in blocks[0]["rows"][k]["ms"]}
        for k in commands}
print(json.dumps(meds, indent=2))
(out / "receipt.json").write_text(json.dumps({
    "authorship": "AI-authored companion panel under user direction",
    "fortran_split_sha256": {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in (mods, driver, exe)},
    "blocks": blocks, "medians_ms": meds, "fortran_build": build, "commands": commands,
}, indent=2) + "\n")
