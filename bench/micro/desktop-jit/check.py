"""AI-authored J3.1 parity test and fixed macOS/arm64 startup-load probe."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
UPSTREAM = REPO / "bench/micro/upstream/bender/perf.ben"
EXPORT = "_desktop_leaf_bundle_v1"
FLAGS = ("-O3", "-fwrapv", "-fno-math-errno", "-ffp-contract=off", "-fvisibility=hidden", "-UNDEBUG")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(path_or_bytes):
    data = path_or_bytes.read_bytes() if isinstance(path_or_bytes, Path) else path_or_bytes
    return hashlib.sha256(data).hexdigest()


def cstr(text):
    return json.dumps(str(text))


def leaf_listing(disassembly, ident):
    # Keep only the fixture executor. Normalize its placement and the direct
    # local branch destinations, never arithmetic immediates or guards.
    symbol = f"\n_nx_{ident}:\n"
    require(disassembly.count(symbol) == 1, f"missing/ambiguous machine-code symbol: {symbol.strip()}")
    rows = re.match(r"(?:[0-9a-f]+\t[^\n]+\n)+", disassembly.split(symbol)[1])[0].splitlines()
    addresses = {int(row.split("\t", 1)[0], 16) for row in rows}
    base = min(addresses)
    lines = []
    for row in rows:
        address, instruction = row.split("\t", 1)
        branch = re.fullmatch(r"((?:b(?:\.[a-z]+)?|[ct]b[n]?z)\t.*?)(0x[0-9a-f]+)", instruction)
        if branch and (target := int(branch[2], 16)) in addresses:
            instruction = f"{branch[1]}+0x{target - base:x}"
        lines.append(f"+0x{int(address, 16) - base:03x}\t{instruction}\n")
    return "".join(lines).encode()


class Check:
    def __init__(self, root, build):
        self.root = root
        self.vm = build / "bender"
        self.archive = build / "libbender.a"
        self.flags = (*FLAGS, "-I", build, "-I", REPO / "src/include")
        # Ignore injected runtime/compiler flags and loader search overrides.
        self.env = {key: val for key, val in os.environ.items()
                    if not key.startswith(("BENDER_", "JANET_", "DYLD_", "LD_"))}
        self.env.update(BENDER_JIT="clang", BENDER_LANES="0", BENDER_NO_PROFILE="1",
                        BENDER_NATIVE_EXECUTORS="1", BENDER_NATIVE_SCALAR_STRIPS="1",
                        BENDER_NATIVE_S4="0")  # Exclude the unused AOT-only cfun forward declaration.
        require((build / ".native-executors-mode").read_text().strip() == "enabled",
                "build with make NATIVE_EXECUTORS=1 first")

    def command(self, *args, settings=None):
        args = list(map(str, args))
        result = subprocess.run(args, cwd=REPO, env=self.env | (settings or {}),
                                capture_output=True, text=True, timeout=60)
        require(result.returncode == 0, f"{args}: exit {result.returncode}\n{result.stdout}{result.stderr}")
        return result

    def clang(self, *args):
        return self.command("/usr/bin/clang", *self.flags, *args)

    def emit(self, kind, source, name):
        location = self.root / kind
        location.mkdir()
        aot = location / "aot"
        aot.mkdir()
        # Select the ordinary Tier-B leaf with the existing AOT threshold knob
        # (no profile or caller-derived optimization facts). Pi doesn't need it.
        normal = self.command(self.vm, REPO / "tools/callgraph.ben", source, "--emit-native-lib", aot,
                              settings={"BENDER_EXECUTOR_LEAF_MIN_CALLS": "0"} if kind == "leaf" else None)
        (location / "aot.log").write_text(normal.stdout + normal.stderr)
        require("native-lib 0 kernels " in normal.stdout, "not a plain Tier-B comparison")
        match = re.fullmatch(rf"(\d+) {re.escape(name)}\n", (aot / "native-executors.txt").read_text())
        require(match is not None and not (aot / "native-continuations.txt").read_bytes(),
                f"{kind}: expected exactly one executor and no continuations")
        ident = match[1]
        adapter = self.command(self.vm, HERE / "emit.ben", source, name, ident, location, kind)
        (location / "admission.log").write_text(adapter.stdout + adapter.stderr)
        body = (location / "body.c").read_bytes()
        unit = (location / "unit.c").read_bytes()
        native_c = aot / "native.c"
        actual = native_c.read_bytes()
        anchor = rb"(?m)^static const BenderNativeCode nx_" + ident.encode() + rb"_code = .+;\n"
        ends = list(re.finditer(anchor, actual))
        require(len(ends) == 1 and actual[:ends[0].end()].endswith(body) and actual.count(body) == 1,
                f"{kind}: adapter executor/descriptor differ from actual AOT TU")
        # Shared preamble and every executor byte, not only the opcode array.
        prefix = actual[:ends[0].end()]
        require(unit.startswith(prefix), f"{kind}: shared preamble differs from actual AOT TU")
        require(len(unit) <= 256 * 1024, f"{kind}: fixture C exceeds cap")
        fixture = "(do\n" + source.read_text() + f"\n{name})\n"
        (location / "fixture.h").write_text(f"#define FIXTURE_NAME {cstr(source.name)}\n"
            f"static const char fixture_source[] = {cstr(fixture)};\n"
            f"#define DESKTOP_BUNDLE {cstr(location / 'leaf.bundle')}\n"
            f"#define DESKTOP_MISSING_BUNDLE {cstr(location / 'absent.bundle')}\n")
        return location, {
            "definition_id": int(ident), "aot_native_c_sha256": sha(native_c),
            "body_sha256": sha(body), "unit_sha256": sha(unit), "body_bytes": len(body),
            "admission_log": adapter.stdout.splitlines(),
        }

    def pi(self):
        # Extract the upstream kernel verbatim; don't compile the workload suite.
        source = self.root / "pi-source.ben"
        source.write_text(re.search(r"(?ms)^\(def pisum-vol .*?(?=^# ---)",
                                    UPSTREAM.read_text())[0])
        loc, receipt = self.emit("pi", source, "pisum")
        common = ("-I", loc, "-I", REPO / "src/core", "-I", REPO / "src/conf",
                  HERE / "pi-host.c", self.archive, "-lm", "-lpthread")
        modes = {}
        for mode, tu, descriptor in (
            ("interp", None, None),
            ("aot", loc / "aot/native.c", f"&nx_{receipt['definition_id']}_code"),
            ("unit", loc / "unit.c", "bender_jit_executor_unit_v1()"),
        ):
            binary = loc / f"host-{mode}"
            defines = () if tu is None else (f"-DPI_EXECUTOR_C={cstr(tu)}", f"-DPI_DESCRIPTOR={descriptor}")
            self.clang(*defines, *common, "-o", binary)
            modes[mode] = json.loads(self.command(binary).stdout)
        expected = modes["interp"]
        require(modes["aot"] == modes["unit"], f"pi: offline execution mismatch: {modes}")
        require(all(expected[key] == modes["unit"][key] for key in expected),
                f"pi: interpreter/linked park or result mismatch: {modes}")
        return receipt | {"execution": modes}

    def leaf(self):
        loc, receipt = self.emit("leaf", HERE / "leaf.ben", "desktop-leaf")
        unit = loc / "unit.c"
        bridge = HERE / "leaf-bundle.c"
        binary = loc / "host"
        aot_c = loc / "main-aot-link.c"
        aot_c.write_text(f"#include {cstr(loc / 'aot/native.c')}\n"
                         "const BenderNativeCode *bender_jit_executor_unit_v1(void) {\n"
                         f"  return &nx_{receipt['definition_id']}_code;\n}}\n")
        common = ("-DBENDER_NATIVE_TELEMETRY=0", "-I", loc, HERE / "leaf-host.c",
                  self.archive, "-lm", "-lpthread")
        self.clang(*common, "-o", binary)
        for name, tu in (("linked-aot", aot_c), ("linked-unit", unit)):
            self.clang("-DDESKTOP_LINKED", *common, bridge, tu, "-o", loc / name)

        bundle = loc / "leaf.bundle"
        start = time.monotonic_ns()
        self.clang("-DBENDER_NATIVE_TELEMETRY=0", "-fPIC", "-bundle", "-Wl,-undefined,error",
                   f"-Wl,-exported_symbol,{EXPORT}", unit, bridge, "-o", bundle)
        receipt["clang_compile_link_ns"] = time.monotonic_ns() - start
        require(bundle.stat().st_size <= 8 * 1024 * 1024, "bundle exceeds cap")
        exports = self.command("/usr/bin/nm", "-gUj", bundle).stdout.split()
        imports = self.command("/usr/bin/nm", "-uj", bundle).stdout.split()
        deps = [line.split()[0] for line in self.command("/usr/bin/otool", "-L", bundle).stdout.splitlines()[1:]]
        load_cmds = self.command("/usr/bin/otool", "-l", bundle).stdout
        require(exports == [EXPORT] and not imports, f"unexpected bundle symbols: {exports}, {imports}")
        require(set(deps) <= {"/usr/lib/libSystem.B.dylib"}
                and not re.search(r"__mod_(?:init|term)_func|__init_offsets|LC_ROUTINES|LC_RPATH", load_cmds),
                f"unexpected bundle dependencies/initializers: {deps}")
        listing_hashes = {}
        for image in (bundle, loc / "linked-aot", loc / "linked-unit"):
            disassembly = self.command("/usr/bin/otool", "-tvV", image).stdout
            listing = leaf_listing(disassembly, receipt["definition_id"])
            (loc / f"{image.name}.asm").write_bytes(listing)
            listing_hashes[image.name] = sha(listing)
        receipt.update(bundle_sha256=sha(bundle), bundle_size=bundle.stat().st_size,
                       exports=exports, imports=imports, dependencies=deps,
                       normalized_leaf_listing_sha256=listing_hashes,
                       normalized_leaf_listings_equal=len(set(listing_hashes.values())) == 1)
        off = subprocess.run([binary, "bundle"], env=self.env | {"BENDER_JIT": ""},
                             capture_output=True, text=True, timeout=10)
        require(off.returncode == 2 and "requires BENDER_JIT=clang" in off.stderr,
                "bundle was not gated by explicit opt-in")
        modes = {}
        for name in ("interp", "missing", "linked-aot", "linked-unit", "bundle"):
            linked = name.startswith("linked-")
            result = self.command(loc / name if linked else binary, "linked" if linked else name)
            if name == "missing":
                require("bundle load refused; interpreting" in result.stderr, "missing bundle did not fall back")
            modes[name] = json.loads(result.stdout)
            m = modes[name]
            native = linked or name == "bundle"
            require(m["result"] == 47 and m["native_return_boundaries_first"] == int(native)
                    and m["native_return_boundaries_warm"] == native * m["warm_calls"], modes)
        return receipt | {"execution": modes}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=REPO / "build",
                        help="matching Make build containing bender, bender.h, libbender.a")
    parser.add_argument("--out", type=Path, help="new private output directory (default: under build/)")
    options = parser.parse_args()
    require(os.getenv("BENDER_JIT") == "clang", "opt in with BENDER_JIT=clang")
    require(platform.system() == "Darwin" and platform.machine() == "arm64", "requires macOS/arm64")
    if options.out:
        root = options.out.resolve()
        root.mkdir(mode=0o700)
    else:
        root = Path(tempfile.mkdtemp(prefix="desktop-jit-", dir=REPO / "build"))
    print(f"scratch: {root}", flush=True)
    build = options.build.resolve()
    check = Check(root, build)
    receipt = {
        "authorship": "AI-authored fixed, isolated desktop JIT probe under user direction",
        "platform": platform.platform(), "compiler": check.command("/usr/bin/clang", "--version").stdout.strip(),
        "revision": check.command("git", "rev-parse", "HEAD").stdout.strip(),
        "runtime_inputs": {name: sha(build / name) for name in ("bender", "bender.h", "libbender.a")},
        "pi": check.pi(), "leaf": check.leaf(),
    }
    (root / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(root / "receipt.json")


if __name__ == "__main__":
    main()
