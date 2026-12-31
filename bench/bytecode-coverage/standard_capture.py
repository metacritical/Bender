"""Capture the benchmark executables and their actual, untimed code listings.

AI-authored by OpenAI GPT-6.2 Astra.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess


ROOT = Path(__file__).resolve().parents[2]
VM = ROOT / "build/bender"
EXT = ROOT / "bench/micro/extended"


def write(path, data):
    path.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def artifact(path):
    if not path.is_file():
        return None
    return {"path": str(path), "bytes": path.stat().st_size, "sha256": digest(path.read_bytes())}


def run(dest, label, argv, cwd, env, timeout=180):
    dest.mkdir(parents=True, exist_ok=True)
    argv = [str(arg) for arg in argv]
    record = {"argv": argv, "cwd": str(cwd), "stdin": "null"}
    process_env = {key: val for key, val in os.environ.items() if not key.startswith("BENDER_")}
    try:
        with (dest / (label + ".out")).open("wb") as out, (dest / (label + ".err")).open("wb") as err:
            p = subprocess.run(argv, cwd=cwd, env={**process_env, **env}, stdin=subprocess.DEVNULL,
                               stdout=out, stderr=err, timeout=timeout)
        record["exit"] = p.returncode
    except (OSError, subprocess.TimeoutExpired) as exc:
        record.update(exit=None, error=str(exc))
    record.update(stdout=artifact(dest / (label + ".out")), stderr=artifact(dest / (label + ".err")),
                  environment=env, timeout_seconds=timeout)
    write(dest / (label + ".json"), record)
    return record


def bytecode(source, dest, env):
    command = run(dest, "bytecode", [VM, ROOT / "tools/bender-codegen/disasm.ben", source], ROOT, env)
    text = (dest / "bytecode.out").read_text()
    names = re.findall(r'^DEF\t"([^"]*)"', text, re.M)
    return {"listing": command["stdout"], "definitions": names,
            "ok": command["exit"] == 0 and bool(names) and "\nINS\t" in text
                  and "UNCOMPILED" not in (dest / "bytecode.err").read_text()}


def launch(mode, source_path, directory, args, cwd, env, build=None):
    if build and build.get("build_exit") != 0:
        return {"status": "build-failed", "code": build}
    cmd = [VM, "--no-jit", source_path] if mode == "vm" else [directory / "app"]
    result = run(directory, "run", [*cmd, *args], cwd, env)
    return {"status": "ran" if result["exit"] == 0 else "run-failed",
            "code": build, "run": str(directory / "run.json"), "stdout": result["stdout"],
            "exit": result["exit"]}


def native(source, dest, env, mode):
    exe = dest / "app"
    build = run(dest, "build", [VM, "build", source, "--production", "--backend", mode, "--no-jit",
                                "--no-pgo", "--no-incremental", "-o", exe], ROOT, env)
    data = {"build": str(dest / "build.json"), "build_exit": build["exit"]}
    if build["exit"] != 0 or not exe.is_file():
        return data
    log = (dest / "build.out").read_text() + (dest / "build.err").read_text()
    native_dir = dest / "app-native"
    manifest = native_dir / "native-executors.txt"
    executors = {}
    if manifest.is_file():
        for line in manifest.read_text().splitlines():
            ident, name = line.split(" ", 1)
            executors[ident] = name
    nm = run(dest, "symbols", ["nm", exe], dest, env)
    symbols = re.findall(r"^\w+\s+[tT]\s+(\S+)$", (dest / "symbols.out").read_text(), re.M)
    # Recursive executors (nr<ID>) and typed ABI kernels have different names
    # from frame executors (nx_<ID>). Keep the actual linked symbol spelling.
    kernel_manifest = native_dir / "native-names.txt"
    kernels = kernel_manifest.read_text().splitlines() if kernel_manifest.is_file() else []
    kernel_symbols = {sym for kernel in kernels for sym in (kernel, kernel + "_wrapper")}
    names = [s for s in symbols if s.lstrip("_") in kernel_symbols or
             re.match(r"^_?(main$|native_init$|nx(?:_|\d|ls_)|nr\d|nw_|nk_)", s)]
    linked = run(dest, "linked", ["objdump", "-d", "--disassemble-symbols=" + ",".join(names), exe],
                 dest, env) if names else None
    text = (dest / "linked.out").read_text() if linked else ""
    listed = re.findall(r"^[0-9a-fA-F]+ <([^>]+)>:\n\s*[0-9a-fA-F]+:", text, re.M)
    obj = native_dir / "native-arm64.o"
    direct_symbols = [s for s in listed if re.fullmatch(r"_?nx_arm64_\d+_body", s)]
    count = re.search(r"direct AOT: (\d+) ARM64 object bodies", log)
    objects = int(count[1]) if count else None
    plan = {ident: name for ident, name in re.findall(r"^def (\d+) (\S+) arity ", log, re.M)}
    function_symbols = {}
    for ident, name in plan.items():
        predicate = re.compile(rf"^_?(?:nr{ident}(?:$|[._])|nx_{ident}(?:$|\.)|"
                               rf"nx_(?:arm64|machine|hb)_{ident}(?:$|[._])|nxls_nx_{ident}_)")
        function_symbols[name] = [s for s in listed if predicate.match(s) or
                                  (name in kernels and s.lstrip("_") in (name, name + "_wrapper"))]
    data.update(executable=artifact(exe), generated_c=artifact(native_dir / "native.c"),
                executors=executors, machine_object=artifact(obj), machine_body_count=objects,
                linked_direct_bodies=direct_symbols, linked_symbols=listed,
                symbols_by_function=function_symbols,
                direct_body_functions=[plan[m[1]] for s in direct_symbols
                                       if (m := re.search(r"arm64_(\d+)_body", s)) and m[1] in plan],
                machine_refusals=re.findall(r"^wpo-machine-refused \d+ (\S+) (.*)$", log, re.M),
                typed_abi_skips=re.findall(r"^native-skip \d+ (\S+) (.*)$", log, re.M),
                linked_listing=linked["stdout"] if linked else None,
                linked_ok=nm["exit"] == 0 and bool(listed) and linked["exit"] == 0,
                direct_evidence_ok=(objects == len(direct_symbols) and bool(objects) == obj.is_file())
                    if mode == "direct" else not obj.is_file())
    if obj.is_file():
        data["object_listing"] = run(dest, "object", ["objdump", "-d", obj], dest, env)["stdout"]
    return data


def per_function(code, names):
    """Separate row-local linked evidence from everything in the shared micro image."""
    if not code or "symbols_by_function" not in code:
        return {}
    return {name: {"symbols": code["symbols_by_function"].get(name, []),
                   "direct_object_body": name in code["direct_body_functions"],
                   "machine_refusals": [msg for fn, msg in code["machine_refusals"] if fn == name],
                   "typed_abi_skips": [msg for fn, msg in code["typed_abi_skips"] if fn == name]}
            for name in names}


def sbcl_build(source, dest, env, symbols, template, serial=False):
    exe = dest / "app"
    paths = {"srcs": source, "bin": exe}
    command = [s.format(**paths) for s in shlex.split(template)]
    idx = command.index("--noinform") + 1
    command[idx:idx] = ["--no-sysinit", "--no-userinit"]
    idx = command.index("--load")
    if serial:
        command[idx:idx + 2] = ["--eval", f'(let ((*features* (remove :sb-thread *features*))) '
                                           f'(load {json.dumps(str(source))}))']
    listing = dest / "disassemble.txt"
    expr = (f'(with-open-file (out {json.dumps(str(listing))} :direction :output :if-exists :supersede) '
            f'(let ((*standard-output* out)) (dolist (name \'({" ".join(symbols)})) '
            '(format t "FUNCTION ~A~%" name) (disassemble name))))')
    command[-2:-2] = ["--eval", expr]
    build = run(dest, "build", command, dest, env)
    text = listing.read_text() if listing.is_file() else ""
    return {"build": str(dest / "build.json"), "build_exit": build["exit"],
            "executable": artifact(exe) if build["exit"] == 0 else None,
            "disassembly": artifact(listing), "functions": re.findall(r"^FUNCTION (\S+)", text, re.M),
            "disassembly_ok": len(re.findall(r"; disassembly for ", text, re.I)) >= len(symbols)}
