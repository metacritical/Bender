#!/usr/bin/env python3
"""AI-authored untimed, live-emitter differential replay (macOS/arm64)."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
DESKTOP = REPO / "tools/desktop-jit"
sys.dont_write_bytecode = True
sys.path.insert(0, str(DESKTOP))
from child import compile_unit

CLANG = "/usr/bin/clang"
EXPORT = b'\n#include "desktop-unit.h"\nDESKTOP_EXPORT_LEAF(1)\n'
FIXTURES = {"reciprocal": True, "arithmetic": False, "cross-limit": True}
LINKED_ONLY = {"inject-last-credit", "inject-full-strip"}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def sha(data):
    if isinstance(data, Path):
        data = data.read_bytes()
    return hashlib.sha256(data).hexdigest()


def trace(raw):
    return [json.loads(line) for line in raw.splitlines()]


def summary(rows):
    completed = [row for row in rows if row["native"]["pc"] < 0]
    parks = [row for row in rows if row["native"]["pc"] >= 0]
    require(completed and parks and all(row["native_entries"] > 0 for row in rows),
            "missing native executions, completions or parks")
    return {
        "completed": len(completed),
        "parks": len(parks),
        "entries": sum(row["native_entries"] for row in completed),
        "divide_exits": sum(row["divide_exits"] for row in completed),
        "latch_pcs": sorted({row["native"]["pc"] for row in parks}),
        "result_bits": {row["case"]: row["native"]["out"] for row in completed},
    }


class Replay:
    def __init__(self, out, build):
        self.out = out
        self.build = build
        self.runtime = build / "desktop-jit/runtime.o"
        self.include = build / "desktop-jit/include"
        require(self.runtime.is_file() and (self.include / "desktop-unit.h").is_file(),
                "build with `make desktop-jit` first")
        for name, source in (
            ("bender.h", REPO / "src/include/bender.h"),
            ("benderconf.h", REPO / "src/conf/benderconf.h"),
            ("bender-native-poll.h", REPO / "src/include/bender-native-poll.h"),
            ("desktop-unit.h", DESKTOP / "desktop-unit.h"),
        ):
            require(sha(self.include / name) == sha(source), f"stale desktop build header {name}")
        self.env = {k: v for k, v in os.environ.items()
                    if not k.startswith(("BENDER_", "JANET_", "DYLD_", "LD_"))}
        self.env.update(BENDER_JIT="clang", BENDER_LANES="0", BENDER_TIMESLICE="1",
                        BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1",
                        BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NATIVE_S4="0")
        self.flags = ("-O3", "-std=c99", "-fno-fast-math", "-ffp-contract=off", "-fwrapv",
                      "-fno-math-errno", "-fno-trapping-math", "-fvisibility=hidden",
                      "-Wall", "-Wextra", "-UNDEBUG", "-DBENDER_NATIVE_EXECUTORS",
                      "-I", self.include, "-I", REPO / "src/core")
        self.host = out / "host"
        self.link(self.host)

    def command(self, *args):
        argv = list(map(str, args))
        proc = subprocess.run(argv, env=self.env, cwd=REPO, capture_output=True, timeout=60)
        if proc.returncode:
            raise RuntimeError(f"{argv}: exit {proc.returncode}\n"
                               f"{proc.stdout[-4096:].decode(errors='replace')}"
                               f"{proc.stderr.decode(errors='replace')}")
        return proc.stdout

    def link(self, binary, *extra):
        self.command(CLANG, *self.flags, *extra, HERE / "replay.c", self.runtime,
                     "-Wl,-export_dynamic", "-lm", "-lpthread", "-o", binary)

    def negative_control(self, fixture, dso):
        proc = subprocess.run([self.host, "negative-control", fixture, dso],
                              env=self.env, cwd=REPO, capture_output=True, timeout=60)
        rows = trace(proc.stdout)
        require(proc.returncode == 1 and b"no native work in enabled slice" in proc.stderr
                and len(rows) == 1 and rows[0]["native_entries"] == 0
                and rows[0]["vm"] == rows[0]["native"],
                f"zero-entry control did not fail closed: {proc.stderr!r}")
        return {"exit": proc.returncode, "entries": 0, "interpreter_parity_would_pass": True}

    def run(self, name, expects_strips):
        fixture = HERE / f"{name}.ben"
        loc = self.out / name
        loc.mkdir(mode=0o700)
        unit = self.command(self.host, "emit", fixture)
        (loc / "unit.c").write_bytes(unit)
        require((b"Unboxed scalar strip" in unit) == expects_strips,
                f"{name}: unexpected strip selection")
        dso = compile_unit(unit + EXPORT, loc, self.include)
        require(self.command("/usr/bin/nm", "-gUj", dso).split() == [b"_desktop_jit_unit"],
                f"{name}: unexpected dynamic exports")
        binary = loc / "linked"
        self.link(binary, "-DREPLAY_LINKED", "-I", loc, HERE / "witness.c")
        traces = {
            "dlopen": self.command(self.host, "dlopen", fixture, dso),
            "linked": self.command(binary, "linked", fixture),
        }
        for mode, raw in traces.items():
            (loc / f"{mode}.jsonl").write_bytes(raw)
        dynamic, linked = trace(traces["dlopen"]), trace(traces["linked"])
        require(dynamic == [{k: v for k, v in row.items() if k != "witness"}
                            for row in linked if row["case"] not in LINKED_ONLY],
                f"{name}: pristine dlopen/witness-linked traces differ")
        witness_final = [row["witness"] for row in linked if row["native"]["pc"] < 0]
        witness = {key: sum(row[key] for row in witness_final) for key in witness_final[0]}
        require(bool(witness["credits"]) == bool(witness["full"]) == expects_strips,
                f"{name}: expected full strip witness")
        require((witness["injections"] == 2) if name == "reciprocal" else not witness["injections"],
                f"{name}: unexpected injection count")
        negative = {"zero_entry_control": self.negative_control(fixture, dso)} if name == "arithmetic" else {}
        return {
            "source_sha256": sha(fixture),
            "emitted_tu_sha256": sha(unit),
            "emitted_tu_bytes": len(unit),
            "dlopen_image_sha256": sha(dso),
            "trace_sha256": {mode: sha(raw) for mode, raw in traces.items()},
            "dlopen": summary(dynamic),
            "linked": summary(linked),
            "linked_witness": witness,
            "boundary_examples": [
                {k: v for k, v in row.items() if k not in ("vm", "native")} | {
                    "pc": row["native"]["pc"], "word": row["native"]["word"],
                    "vm_remaining": row["vm"]["remaining"], "native_remaining": row["native"]["remaining"],
                }
                for row in linked if (
                    (row["case"] in ("cross-130", "cross-200") and not row["round"])
                    or (name == "reciprocal" and (
                        (row["case"] == "sole-credit" and not row["round"]) or row["injected"] or row["preset"]
                    ))
                )
            ],
        } | negative


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=REPO / "build")
    parser.add_argument("--out", type=Path, help="fresh private output directory (default: under build/)")
    args = parser.parse_args()
    require(platform.system() == "Darwin" and platform.machine() == "arm64", "requires macOS/arm64")
    build = args.build.resolve()
    if args.out:
        out = args.out.resolve()
        out.mkdir(mode=0o700)
    else:
        out = Path(tempfile.mkdtemp(prefix="reduction-replay-", dir=build))
    print(f"scratch: {out}", flush=True)
    replay = Replay(out, build)
    receipt = {
        "authorship": "AI-authored differential replay under user direction",
        "platform": platform.platform(),
        "compiler": replay.command(CLANG, "--version").decode().strip(),
        "revision": replay.command("git", "rev-parse", "HEAD").decode().strip(),
        "runtime_object_sha256": sha(replay.runtime),
        "vm_environment": {k: v for k, v in replay.env.items() if k.startswith("BENDER_")},
        "fixtures": {name: replay.run(name, strips) for name, strips in FIXTURES.items()},
    }
    (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(out / "receipt.json")


if __name__ == "__main__":
    main()
