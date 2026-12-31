"""Count source-attributed VM dispatches, separately from static bytecode and AOT.

AI-authored by OpenAI GPT-6.2 Astra. Use a BENDER_TTFX_SITE_PROFILE build.
"""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def opcodes():
    header = (ROOT / "src/include/bender.h").read_text()
    enum = header.split("enum BenderOpCode {", 1)[1].split("JOP_INSTRUCTION_COUNT", 1)[0]
    ops = re.findall(r"\b(JOP_\w+)\s*,", re.sub(r"/\*.*?\*/", "", enum, flags=re.S))
    asm = (ROOT / "src/core/asm.c").read_text().split("bender_ops[] = {", 1)[1].split("};", 1)[0]
    mnemonics = {op: name for name, op in re.findall(r'\{"(\w+)",\s*(JOP_\w+)\}', asm)}
    if len(set(ops)) != len(ops) or set(ops) != mnemonics.keys():
        raise ValueError("opcode enum and assembler names disagree")
    return [mnemonics[op] for op in ops]


def parse(log, source, ops):
    count = Counter()
    sites = []
    reports = []
    current = None
    for line in log.splitlines():
        if line.startswith("ttfx-site-profile "):
            header = re.fullmatch(r"ttfx-site-profile defs=(\d+) dropped=(\d+)", line)
            if not header:
                raise ValueError("malformed site header")
            reports.append(list(map(int, header.groups())))
            current = None
        elif line.startswith("site-def="):
            m = re.fullmatch(r"site-def=(\d+) source=(.*?) name=(.*?) words=(\d+) hash=([a-f0-9]+) total=(\d+)", line)
            if not m:
                raise ValueError("malformed definition row")
            current = m.groups()
        elif line.startswith("site="):
            m = re.fullmatch(r"site=(\d+) pc=(\d+) op=(\d+) count=(\d+) calls=(\d+)", line)
            if not m or current is None or m[1] != current[0]:
                raise ValueError("unattributable/interleaved site row")
            if current[1] != str(source):
                continue
            pc, opcode, hits = map(int, m.groups()[1:4])
            if not (0 <= pc < int(current[3]) and 0 <= opcode < len(ops) and hits > 0):
                raise ValueError("invalid benchmark dispatch row")
            sites.append([current[2], current[4], pc, ops[opcode], hits])
            count[ops[opcode]] += hits
    if not reports or not sites:
        raise ValueError("no source-attributed benchmark dispatches")
    return count, sites, reports


def run(vm, out, plan, timeout):
    ops = opcodes()
    out.mkdir(parents=True, exist_ok=True)
    if len({r["id"] for r in plan}) != len(plan):
        raise ValueError("duplicate workload IDs")
    manifest = out / "plan.json"
    if manifest.exists() and json.loads(manifest.read_text()) != plan:
        raise ValueError(f"{out}: existing plan differs; use a new directory")
    manifest.write_text(json.dumps(plan, indent=2) + "\n")
    vm_hash = hashlib.sha256(vm.read_bytes()).hexdigest()
    for row in plan:
        if not re.fullmatch(r"[\w.-]+", row["id"]) or row["id"] in (".", ".."):
            raise ValueError("invalid workload ID")
        directory = out / row["id"]
        directory.mkdir(exist_ok=True)
        source = (ROOT / row["source"]).resolve(strict=True)
        args = [str(vm), "--no-jit", str(source), *row.get("args", [])]
        env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
        env.update(BENDER_NO_PROFILE="1", BENDER_TTFX_SITE_PROFILE="1", BENDER_PATH=str(ROOT / "lib"))
        cwd = ROOT / row["cwd"] if "cwd" in row else directory
        data = row.get("stdin", "").encode()
        record = dict(workload=row, command=args, cwd=str(cwd), status="failed", counts={}, vm_sha256=vm_hash)
        try:
            with (directory / "stdout").open("wb") as stdout, (directory / "sites.log").open("wb") as stderr:
                result = subprocess.run(args, input=data, cwd=cwd, env=env, stdout=stdout, stderr=stderr,
                                        timeout=row.get("timeout", timeout))
            record["returncode"] = result.returncode
            if result.returncode:
                raise ValueError(f"exit {result.returncode}")
            counts, sites, reports = parse((directory / "sites.log").read_text(errors="replace"), source, ops)
            output = (directory / "stdout").read_bytes()
            if "expected" in row and output != row["expected"].encode():
                raise ValueError("workload output differs from its oracle")
            (directory / "sites.json").write_text(json.dumps(sites) + "\n")
            record.update(status="observed", counts=dict(counts), vm_reports=reports,
                          stdout_sha256=hashlib.sha256(output).hexdigest(),
                          source_sha256=hashlib.sha256(source.read_bytes()).hexdigest())
        except (ValueError, OSError, subprocess.TimeoutExpired) as err:
            record["reason"] = str(err)
        (directory / "receipt.json").write_text(json.dumps(record, indent=2) + "\n")
        print(row["id"], record["status"], len(record["counts"]), record.get("reason", ""), flush=True)


def report(dirs, output, required):
    ops = opcodes()
    seen = set()
    rows = []
    witnesses = {}
    named_witnesses = {}
    dropped = 0
    groups = []
    for directory in dirs:
        reached = set()
        plan = json.loads((directory / "plan.json").read_text())
        for expected in plan:
            path = directory / expected["id"] / "receipt.json"
            if not path.exists():
                rows.append({"receipt": str(path), "status": "not run", "source": expected["source"]})
                continue
            row = json.loads(path.read_text())
            if row["workload"] != expected:
                raise ValueError(f"stale workload: {path}")
            rows.append({"receipt": str(path), "status": row["status"], "source": row["workload"]["source"]})
            if row["status"] == "observed":
                source = (ROOT / expected["source"]).resolve(strict=True)
                if hashlib.sha256(source.read_bytes()).hexdigest() != row["source_sha256"]:
                    raise ValueError(f"source changed: {source}")
                stdout = (path.parent / "stdout").read_bytes()
                if row["returncode"] != 0 or hashlib.sha256(stdout).hexdigest() != row["stdout_sha256"]:
                    raise ValueError(f"unsuccessful or altered run: {path}")
                if "expected" in expected and stdout != expected["expected"].encode():
                    raise ValueError(f"checksum replay disagrees: {path}")
                # The capture may have been transported to a different checkout.
                original = Path(row["command"][2])
                counts, sites, reports = parse((path.parent / "sites.log").read_text(errors="replace"), original, ops)
                if dict(counts) != row["counts"]:
                    raise ValueError(f"counts differ from raw site log: {path}")
                dropped += sum(lost for _, lost in reports)
                reached.update(counts)
                for name, code_hash, pc, mnemonic, hits in sites:
                    witness = {"workload": expected["id"], "source": expected["source"],
                               "definition": name, "definition_hash": code_hash, "pc": pc, "dispatches": hits}
                    witnesses.setdefault(mnemonic, witness)
                    if name not in ("", "thunk", "main", "run-panel", "list-definition"):
                        named_witnesses.setdefault(mnemonic, witness)
        groups.append({"directory": str(directory), "observed": sorted(reached), "new": sorted(reached - seen)})
        seen.update(reached)
    unknown = seen - set(ops)
    if unknown:
        raise ValueError(f"unrecognized mnemonics: {unknown}")
    data = {"mnemonics": len(ops), "dispatched": sorted(seen), "missing": sorted(set(ops) - seen),
            "workloads": rows, "groups": groups, "first_witness": witnesses,
            "named_witness": named_witnesses, "dropped_events": dropped}
    output.write_text(json.dumps(data, indent=2) + "\n")
    print(f"Source-attributed dispatches: {len(seen)}/{len(ops)}; missing: {', '.join(data['missing']) or 'none'}")
    if required and (set(named_witnesses) != set(ops) or dropped or any(r["status"] != "observed" for r in rows)):
        raise SystemExit(1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    cmd = parser.add_subparsers(dest="command", required=True)
    execute = cmd.add_parser("run")
    execute.add_argument("--vm", type=Path, required=True)
    execute.add_argument("--plan", type=Path, required=True, help="JSON array: id, source, args, optional cwd/stdin/expected")
    execute.add_argument("--out", type=Path, required=True)
    execute.add_argument("--timeout", type=int, default=120)
    summarize = cmd.add_parser("report")
    summarize.add_argument("directories", type=Path, nargs="+")
    summarize.add_argument("--out", type=Path, required=True)
    summarize.add_argument("--require-all", action="store_true")
    args = parser.parse_args()
    if args.command == "run":
        run(args.vm.resolve(strict=True), args.out.resolve(), json.loads(args.plan.read_text()), args.timeout)
    else:
        report(args.directories, args.out, args.require_all)
