"""Run serially from this directory after make all (macOS ARM64)."""
import json
import os
import socket
import subprocess as sp
import tempfile
import time
from pathlib import Path
from statistics import median

root = Path(__file__).resolve().parents[2]
b = root / "build/bender"
os.environ.update(BENDER_NO_PROFILE="1", CPATH=str(root / "src/conf"))
names = ["vm", "aot", "wpo", "bun", "deno", "node"]
out = {"version": sp.check_output([b, "-v"], text=True).strip()}


def install(mode, cmd, dest):
    pkg = dest / "pkg"
    pkg.mkdir()
    (pkg / "info.jdn").write_text('{:name "small"}')
    (pkg / "bundle.ben").write_text('(defn install [m &] (bundle/add-file m "small.ben"))')
    (pkg / "small.ben").write_text("(def value 42)")
    (pkg / "index.js").write_text("export const value = 42;")
    (pkg / "package.json").write_text('{"name":"small","version":"1.0.0"}')
    (dest / "package.json").write_text('{"private":true,"dependencies":{"small":"file:./pkg"}}')
    target = dest / "installed"
    target.mkdir()
    env = dict(os.environ, BENDER_PATH=str(target), DENO_DIR=str(dest / "deno"),
               npm_config_cache=str(dest / "npm"), BUN_INSTALL_CACHE_DIR=str(dest / "bun"))
    commands = {"node": ["npm", "install", "--offline", "--no-audit", "--no-fund", "--ignore-scripts"],
                "deno": ["deno", "install", "--node-modules-dir=auto", "--cached-only"],
                "bun": ["bun", "install", "--ignore-scripts", "--offline"]}
    t = time.perf_counter()
    sp.check_output(commands.get(mode, cmd + [target]), cwd=dest, env=env)
    ms = (time.perf_counter() - t) * 1000
    file = dest / "node_modules/small/index.js" if mode in commands else target / "small.ben"
    assert file.read_bytes() == (pkg / file.name).read_bytes()
    return ms


def http(cmd, port):
    with tempfile.TemporaryFile() as log:
        server = sp.Popen(cmd + [str(port)], stderr=log)
        try:
            for _ in range(200):
                if server.poll() is not None:
                    log.seek(0)
                    raise RuntimeError(log.read())
                try:
                    socket.create_connection(("127.0.0.1", port)).close()
                    break
                except OSError:
                    time.sleep(.01)
            return float(sp.check_output([tmp / "load", str(port)]))
        finally:
            server.terminate()
            server.wait()


def panel(task, count):
    src = Path(task + ".ben").resolve()
    cmds = {"vm": [b, src]}
    for mode, flag in [("aot", "--no-wpo"), ("wpo", "--wpo")]:
        exe = tmp / (task + mode)
        sp.check_call([b, "build", src, "--release", flag, "--no-pgo",
                       "--no-incremental", "-o", exe], stdout=sp.DEVNULL)
        cmds[mode] = [exe]
    for mode in names[3:]:
        flags = ["run", "--allow-net"] if mode == "deno" else []
        cmds[mode] = [mode, *flags, task + ".mjs"]
    if task == "http":
        cmds["node-tcp"] = ["node", "raw.mjs"]
    rows = out[task] = {k: [] for k in cmds}
    for i in range(-1 if task in ("start", "install") else 0, count):
        keys = list(cmds)
        j = i % len(keys)
        for k, mode in enumerate(keys[j:] + keys[:j]):
            cmd = cmds[mode]
            if task == "install":
                with tempfile.TemporaryDirectory(dir=tmp) as d:
                    value = install(mode, cmd, Path(d))
            elif task == "http":
                value = http(cmd, 26500 + i * 10 + k)
            else:
                t = time.perf_counter()
                result = sp.check_output(cmd, text=True).split()
                value = (time.perf_counter() - t) * 1000
                if task != "start":
                    value = float(result[0])
                    assert int(result[1]) == (10000 if task == "sql" else 1209575029)
                    if task == "sql":
                        out.setdefault("sqlite", {})[mode] = result[2]
            if i >= 0:
                rows[mode].append(round(value, 4))
    print(task, {k: round(median(v), 3) for k, v in rows.items()}, flush=True)
    Path("samples.json").write_text(json.dumps(out, indent=2) + "\n")


with tempfile.TemporaryDirectory() as d:
    tmp = Path(d).resolve()
    sp.check_call(["clang", "-O3", "load.c", "-o", tmp / "load"])
    for task, count in [("install", 5), ("start", 20), ("sql", 7), ("cpu", 3), ("http", 3)]:
        panel(task, count)
