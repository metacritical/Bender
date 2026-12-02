#!/usr/bin/env python3
"""AI-authored private CLI build and separate scheduler counter witness."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
OUT = HERE / ".build"
FIELDS = (
    "root_driver_calls", "specialized_entries", "resumes", "event_waits",
    "normal_completions", "quantum_requeues", "uncontested_requeues", "restarts",
)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def witness(source):
    def replace(old, new, count):
        nonlocal source
        if source.count(old) != count:
            raise ValueError(f"expected {count} occurrences of {old!r}")
        source = source.replace(old, new)

    header = "BenderFiber *bender_loop1(void) {"
    replace(header, """
/* Experiment only: count on lane zero, report whether restarts really occurred. */
static BENDER_THREAD_LOCAL unsigned long long wave_counts[8];
__attribute__((destructor)) static void wave_report(void) {
    fprintf(stderr, "wave-count %llu %llu %llu %llu %llu %llu %llu %llu\\n",
            wave_counts[0], wave_counts[1], wave_counts[2], wave_counts[3],
            wave_counts[4], wave_counts[5], wave_counts[6], wave_counts[7]);
}
""" + header, 1)
    switch = 'const char *v = getenv("BENDER_ROOT_TURN_REUSE");'
    replace(switch, "++wave_counts[0];\n    " + switch, 1)
    entry = "static BenderFiber *bender_run_root_turns(int drive) {"
    replace(entry, entry + "\n    ++wave_counts[1];", 1)
    resume = "BenderSignal sig = bender_continue_signal(task.fiber, task.value, &res, task.sig);"
    replace(resume, resume + """
        ++wave_counts[2];
        wave_counts[3] += sig == BENDER_SIGNAL_EVENT;
        wave_counts[4] += sig == BENDER_SIGNAL_OK;""", 2)
    queue = "bender_schedule_signal(task.fiber, bender_wrap_nil(), BENDER_SIGNAL_OK);"
    replace(queue, """++wave_counts[5];
            wave_counts[6] += bender_vm.spawn.head == bender_vm.spawn.tail;
            """ + queue, 2)
    jump = "goto bender_next_turn;"
    replace(jump, "++wave_counts[7];\n        " + jump, 2)
    return source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boot", type=Path, default=REPO / "build" / "bender_boot")
    args = parser.parse_args()
    boot = args.boot.resolve()
    OUT.mkdir(exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    cc = ["cc", "-O2", "-g", "-std=c99", "-Wall", "-Wextra", "-Isrc/include",
          "-Isrc/conf", "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS",
          "-DBENDER_ROOT_TURN_REUSE"]
    commands = []

    def run(cmd, stdout=None):
        cmd = list(map(str, cmd))
        commands.append(cmd)
        subprocess.run(cmd, cwd=REPO, env=env, check=True, stdout=stdout)

    raw = OUT / "bender.c"
    with raw.open("w") as f:
        run([boot, ".", "BENDER_PATH", "/usr/local/lib/bender"], stdout=f)
    counts = OUT / "witness.c"
    counts.write_text(witness(raw.read_text()))
    shell = OUT / "shell.o"
    run(cc + ["-c", "src/mainclient/shell.c", "-o", shell])
    for name, source in (("bender", raw), ("witness", counts)):
        obj = OUT / f"{name}.o"
        run(cc + ["-c", source, "-o", obj])
        run(["cc", "-rdynamic", *cc[1:], "-o", OUT / name, obj, shell, "-lm", "-lpthread", "-ldl"])
        print(f"built {OUT / name}", flush=True)
    version = subprocess.check_output(["cc", "--version"], text=True)
    metadata = {
        "head": subprocess.check_output(["git", "rev-parse", "HEAD"], text=True, cwd=REPO).strip(),
        "tracked_runtime_status": subprocess.check_output(
            ["git", "status", "--short", "--", "src"], text=True, cwd=REPO).splitlines(),
        "compiler": version.strip(),
        "commands": commands,
        "sha256": {p.name: digest(p) for p in (boot, raw, counts, OUT / "bender", OUT / "witness")},
    }
    (HERE / "build.json").write_text(json.dumps(metadata, indent=2) + "\n")


if __name__ == "__main__":
    main()
