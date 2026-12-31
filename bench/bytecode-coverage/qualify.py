"""Qualify VM mnemonic coverage and check independent supplemental SBCL peers.

The instrumented VM must have been built at the current runtime revision.
A normal interpreter does not emit usable site records.
AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import runpy
import subprocess

from dispatch import ROOT, report, run

HERE = Path(__file__).resolve().parent
PLAN = runpy.run_path(str(HERE / "replay-plan.py"))


def checked(args, out, label, env):
    with (out / f"{label}.stdout").open("wb") as stdout, (out / f"{label}.stderr").open("wb") as stderr:
        subprocess.run(args, check=True, stdout=stdout, stderr=stderr, cwd=out, env=env, timeout=120)
    return (out / f"{label}.stdout").read_bytes()


def compare_images(out, vm, row, env):
    backends = ["c", "direct"] if platform.machine().lower() in ("aarch64", "arm64") else ["c"]
    for backend in backends:
        label = f"{row['id']}-{backend}"
        exe = out / label
        checked([vm, "build", ROOT / row["source"], "--production", "--backend", backend,
                 "--no-pgo", "--no-jit", "--no-incremental", "-o", exe], out, label + "-build", env)
        if checked([exe, *row["args"]], out, label + "-replay", env) != row["expected"].encode():
            raise ValueError(f"{label}: image output differs from SBCL")


def qualify(out, vm, aot_vm):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env["XDG_CACHE_HOME"] = str(out / "cache")
    sbcl = ["sbcl", "--noinform", "--no-sysinit", "--no-userinit"]
    info = dict(checkout_commit=subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
                platform=platform.platform(), machine=platform.machine(), vm=str(vm),
                vm_sha256=hashlib.sha256(vm.read_bytes()).hexdigest(),
                vm_version=checked([vm, "-v"], out, "vm-version", env).decode().strip(),
                sbcl_version=checked(["sbcl", "--version"], out, "sbcl-version", env).decode().strip())
    if aot_vm:
        info.update(aot_vm=str(aot_vm), aot_vm_sha256=hashlib.sha256(aot_vm.read_bytes()).hexdigest(),
                    aot_vm_version=checked([aot_vm, "-v"], out, "aot-version", env).decode().strip())
    (out / "tools.json").write_text(json.dumps(info, indent=2) + "\n")
    baseline, supplemental = PLAN["baseline"](), PLAN["supplement"]()
    # Use the independent SBCL run as the checksum oracle before accepting
    # dispatch evidence from these added workloads.
    for row in supplemental:
        label = row["id"]
        cl = (ROOT / row["source"]).with_suffix(".lisp")
        if label == "supplemental-runtime":
            cmds = [(*sbcl, "--non-interactive", "--load", cl, "--eval",
                     f'(supplemental-runtime:run-panel "{mode}" {int(row["args"][1])} {int(row["args"][2])})')
                    for mode in ("replay", "list")]
        else:
            cmds = [(*sbcl, "--script", cl, row["args"][0], mode) for mode in ("checksum", "disasm")]
        value = checked(cmds[0], out, f"{label}-sbcl", env)
        listing = checked(cmds[1], out, f"{label}-sbcl-machine", env)
        if not value.strip() or b"disassembly for " not in listing.lower():
            raise ValueError(f"{label}: missing SBCL output or machine code")
        row["expected"] = value.decode()
        if aot_vm:
            compare_images(out, aot_vm, row, {**env, "BENDER_NO_PROFILE": "1",
                           "BENDER_TOOLS": str(ROOT / "tools"), "BENDER_PATH": str(ROOT / "lib")})
    run(vm, out / "existing", baseline, 120)
    run(vm, out / "supplemental", supplemental, 120)
    report([out / "existing", out / "supplemental"], out / "coverage.json", True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-vm", type=Path, required=True)
    parser.add_argument("--aot-vm", type=Path, help="also build and replay production images with this regular Bender")
    parser.add_argument("--out", type=Path, required=True, help="new private evidence directory")
    args = parser.parse_args()
    qualify(args.out.resolve(), args.site_vm.resolve(strict=True),
            args.aot_vm.resolve(strict=True) if args.aot_vm else None)
