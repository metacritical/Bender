"""AI-authored build support for the offline AOT matrix campaign."""

import hashlib
import importlib.util
from pathlib import Path
import subprocess
import time

from mandel_lower import lower

HERE = Path(__file__).resolve().parent
MICRO = HERE.parent
SUITE = MICRO / "upstream/bender/perf.ben"
JULIA_SUITE = MICRO / "upstream/julia/perf.jl"
INDEX_PATCH = MICRO / "matrix-index/index.patch"
WITNESS = MICRO / "matrix-index/dgemm-witness.c"
ORACLE = MICRO / "aot/results-2026-12-01.json"
OLD_FILL = {"buffer-rand!", "randmatmul"}
FIB_PUBLISHED = "native_init: fib-frame descriptor published"
ARM_TRANSFORMS = {
    "baseline": (),
    "bulk_only": ("fill",),
    "typed_only": ("small",),
    "combined": ("fill", "small"),
}
BLAS = "/System/Library/Frameworks/Accelerate.framework/Accelerate"
SETTINGS = {
    "LC_ALL": "C",
    "TZ": "UTC",
    "BENDER_JIT": "off",  # historical offline AOT arms never acquire a live unit
    "BENDER_NATIVE_EXECUTORS": "1",
    # Historical arms stay fixed. Only the additional ordinary compiler arm
    # opts back in at emission time (not during execution).
    "BENDER_NATIVE_ARRAY_REGIONS": "0",
    "BENDER_NATIVE_SCALAR_STRIPS": "1",
    "BENDER_NATIVE_TVEC": "1",
    "BENDER_TIMESLICE": "1",
    "BENDER_NO_PROFILE": "1",
    "BENDER_BLAS_LIB": BLAS,
    "JULIA_NUM_THREADS": "1",
    "JULIA_NUM_GC_THREADS": "1,0",
    "JULIA_PKG_OFFLINE": "true",
    "OPENBLAS_NUM_THREADS": "1",
    "VECLIB_MAXIMUM_THREADS": "1",
    "OMP_NUM_THREADS": "1",
    "MKL_NUM_THREADS": "1",
    "BLIS_NUM_THREADS": "1",
}
LINK_FLAGS = (
    "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
    "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NO_PGO", "-rdynamic",
)


def sha(path):
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def hashes(paths):
    return {str(p): sha(p) for p in sorted(set(paths))}


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"expected exactly one occurrence of {old!r}")
    return text.replace(old, new)


def without_fib_frame(text):
    declaration = ("\n/* fib-frame image descriptor */\n"
                   "extern const BenderNativeCode bender_native_fib_frame_code;\n")
    begin = "    /* fib-frame image publication begin */\n"
    end = "    /* fib-frame image publication end */\n"
    if text.count(begin) != 1 or text.count(end) != 1:
        raise ValueError("expected one fib-frame publication block")
    left, section = text.split(begin)
    publication, right = section.split(end)
    if publication.count("bender_native_registry_add(&bender_native_fib_frame_code);") != 1:
        raise ValueError("missing exact fib-frame descriptor publication")
    return replace_once(left + right, declaration, "")


def arm_plan(paths, smoke):
    missing = [name for name, path in paths.items() if not path.is_file()]
    if missing and not smoke:
        raise ValueError(f"missing transform(s): {', '.join(missing)}; partial arms require --smoke")
    arms = dict(ARM_TRANSFORMS)
    if "normal" in paths:
        arms["combined_normal"] = ("fill", "small", "normal")
    if "amortize" in paths:
        if "normal" not in paths:
            raise ValueError("matrix-call amortization requires the bulk normal control")
        arms["combined_amortized"] = ("fill", "small", "normal", "amortize")
    enabled = {a: steps for a, steps in arms.items() if not set(steps).intersection(missing)}
    return enabled, [a for a in arms if a not in enabled]


def load_transform(path):
    # Compile the exact hashed source, not a potentially stale local .pyc.
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    exec(compile(path.read_bytes(), str(path), "exec"), module.__dict__)
    if not callable(getattr(module, "transform", None)):
        raise ValueError(f"{path}: expected transform(source: str) -> str")
    return module.transform


def generate_sources(root, runner, paths, plan, direct_print=False):
    base = root / "baseline" / "perf.ben"
    base.parent.mkdir()
    patch = runner.run(root / "row-offsets", [
        "/usr/bin/patch", "-f", "-F", "0", "-o", base, SUITE, INDEX_PATCH,
    ])
    if any(word in patch["stdout"].lower() for word in ("offset ", "fuzz")):
        raise ValueError("row-offset patch no longer applies exactly")
    available = {step for steps in plan.values() for step in steps}
    transforms = {step: load_transform(paths[step]) for step in sorted(available)}
    text = {"baseline": base.read_text()}
    if direct_print:
        text["baseline"] = replace_once(
            text["baseline"], '(buffer/push-string buf (string/format "%d %d\\n" i (+ i 1)))',
            '(buffer/format buf "%d %d\\n" i (+ i 1))')
        base.write_text(text["baseline"])
    for arm, steps in plan.items():
        if not steps:
            continue
        value = text["baseline"]
        for step in steps:
            changed = transforms[step](value)
            if not isinstance(changed, str) or not changed or changed == value:
                raise ValueError(f"{arm}: {step} produced no transformed source")
            value = changed
        text[arm] = value
    if "combined" in text and transforms["fill"](text["typed_only"]) != text["combined"]:
        raise ValueError("transforms do not commute on the row-offset baseline")
    if "combined_normal" in text:
        normal_baseline = transforms["normal"](text["baseline"])
        if transforms["small"](transforms["fill"](normal_baseline)) != text["combined_normal"]:
            raise ValueError("normal transform does not commute with both matrix transforms")
    if len(set(text.values())) != len(plan):
        raise ValueError("two Bender arms produced identical source")
    sources = {}
    for arm, source in text.items():
        path = root / arm / "perf.ben"
        # Keep this launcher and the vendored timing loop unchanged.
        dispatch = "(defn main [&]"
        if source.count(dispatch) != 1 or source.split(dispatch)[1] != text["baseline"].split(dispatch)[1]:
            raise ValueError(f"{arm}: suite entrypoint changed")
        start, end = "(def NITER 5)", "# ------------------------------------------------------------- fibonacci"
        if (source.count(start) != 1 or source.count(end) != 1
                or source.split(start)[1].split(end)[0] != text["baseline"].split(start)[1].split(end)[0]):
            raise ValueError(f"{arm}: vendored best-of-five timing changed")
        if arm != "baseline":
            path.parent.mkdir()
            path.write_text(source)
        sources[arm] = path
    return sources, patch


def selective_native(text, manifest, require_old):
    rows = [line.split(" ", 1) for line in manifest.splitlines()]
    if not rows or any(len(r) != 2 or not r[0].isdigit() or not r[1] for r in rows):
        raise ValueError("invalid or empty executor manifest")
    names = dict(rows)
    if len(names) != len(rows):
        raise ValueError("duplicate executor IDs")
    excluded = {i: name for i, name in names.items() if name in OLD_FILL}
    if require_old and (set(excluded.values()) != OLD_FILL or len(excluded) != len(OLD_FILL)):
        raise ValueError("old fill must have both expected executor descriptors before selective admission")
    for i in excluded:
        register = f"case {i}: ok = bender_native_register(f, &nx_{i}_code); break;"
        registry = f"    bender_native_registry_add(&nx_{i}_code);"
        # Keep descriptor/counter code, but disable lazy and eager attachment.
        text = replace_once(text, register, f"case {i}: break; /* matrix panel: VM fill */")
        text = replace_once(text, registry, "    /* matrix panel: VM fill */")
    return text, names, excluded


class Runner:
    def __init__(self, root, runtime, compiler, sdk):
        self.cwd = runtime
        self.vm = runtime / "build/bender"
        self.archive = runtime / "build/libbender.a"
        self.cc = compiler
        self.env = dict(SETTINGS, PATH="/usr/bin:/bin:/usr/sbin:/sbin",
                        SDKROOT=str(sdk), BENDER_TOOLS=str(runtime / "tools"))
        for key, name in (("HOME", "home"), ("XDG_CACHE_HOME", "cache"), ("TMPDIR", "tmp")):
            path = root / name
            path.mkdir()
            self.env[key] = str(path)
        # No name-specific Julia init, global user depot, or package server.
        self.env["JULIA_DEPOT_PATH"] = str(root / "julia-depot") + ":"

    def run(self, log, cmd, *, overrides=None, timeout=180):
        argv = [str(x) for x in cmd]
        started = time.perf_counter_ns()
        p = subprocess.run(argv, cwd=self.cwd, env={**self.env, **(overrides or {})},
                           stdin=subprocess.DEVNULL, capture_output=True, timeout=timeout)
        elapsed_ms = (time.perf_counter_ns() - started) / 1_000_000
        log.with_suffix(".stdout").write_bytes(p.stdout)
        log.with_suffix(".stderr").write_bytes(p.stderr)
        if p.returncode:
            raise RuntimeError(f"{argv}: exit {p.returncode}; see {log.with_suffix('.stderr')}")
        return dict(command=argv, elapsed_ms=elapsed_ms,
                    stdout=p.stdout.decode(errors="replace"), stderr=p.stderr.decode(errors="replace"))

    def link(self, log, binary, image, native):
        return self.run(log, [self.cc, *LINK_FLAGS, "-Ibuild", "-Isrc/include",
                              image, native, self.archive, "-lm", "-lpthread", "-o", binary])

    def build_module(self, root, source, name, env_key, flags=()):
        # The transformed port loads this bundle, which resolves public Bender
        # APIs against the exact statically linked provider. All launch
        # environments get the same module path; only typed sources load it.
        module = root / f"{name}.so"
        build = self.run(root / f"{name}-build", [
            self.cc, "-O3", "-std=c99", "-Wall", "-Wextra", "-fPIC", "-fvisibility=hidden",
            "-fno-fast-math", "-ffp-contract=off", "-bundle", "-undefined", "dynamic_lookup",
            "-Isrc/include", "-Isrc/conf", "-Isrc/core", *flags, source, "-lm", "-o", module,
        ])
        self.env[env_key] = str(module)
        return dict(compile_and_link=build, sha256=hashes([module]))

    def build(self, src, arm, *, mandel=None, control=None, fib_frame=None, array_regions=False):
        folder = src.parent if control is None else src.parent.parent / arm
        binary = folder / "suite"
        if control is not None:
            folder.mkdir()
        if fib_frame and (control is None or mandel is not True):
            raise ValueError("fib-frame requires the promoted Mandelbrot control")
        staged = src.parent / "suite"
        native_dir = staged.with_name("suite-native")
        if fib_frame:
            # Same native emitter option as --aot. Reuse the exact sealed
            # control image (a new mkimage process can reorder its hash tables).
            native_dir = folder / "suite-native"
            emit = self.run(folder / "emit", [
                self.vm, self.cwd / "tools/callgraph.ben", src, "--emit-native-lib", native_dir,
                "--native-fib-frame",
            ], overrides={"BENDER_NATIVE_ARRAY_REGIONS": "1"} if array_regions else None)
            for original in staged.with_name("suite-native").iterdir():
                if original.name == "native.c" or (array_regions and original.name == "native-executors.txt"):
                    continue
                if original.read_bytes() != (native_dir / original.name).read_bytes():
                    raise ValueError(f"{arm}: native sidecar {original.name} changed")
        elif control is None:
            emit = self.run(folder / "emit", [
                self.vm, "--aot", src, "--native", "--no-auto-pgo", "-c", "-o", staged,
            ])
        else:
            emit = control["emit"]
        image = staged.with_suffix(".c")
        emitted = native_dir / "native.c"
        manifest = native_dir / "native-executors.txt"
        text, names, excluded = selective_native(emitted.read_text(), manifest.read_text(),
                                                  arm in {"baseline", "typed_only"})
        receipt = dict(emit=emit, executor_manifest=names, refused_executor_ids=excluded)
        native = folder / "native-selective.c"
        if mandel is not None:
            shape, text = lower(text, promote=mandel)
            receipt["mandel_register"] = dict(shape.metadata(), promoted=mandel)
        expected = dict(control["executor_manifest"]) if control is not None else {}
        if array_regions:
            added = {i: name for i, name in names.items() if i not in expected}
            if list(added.values()) != ["qsort!"]:
                raise ValueError(f"expected only the partition executor, got {added}")
            expected.update(added)
            report = (native_dir / "native-array-scans.jdn").read_text()
            if '"qsort!" :partition @[12 17]' not in report:
                raise ValueError("missing compiled scan heads")
            receipt["array_regions"] = dict(control=fib_frame, compiler_plan=report)
        if control is not None and (names != expected
                                     or excluded != control["refused_executor_ids"]):
            raise ValueError(f"{arm}: refusing to change native admission relative to control")
        if fib_frame:
            if not array_regions and without_fib_frame(text) != (folder.parent / fib_frame / "native-selective.c").read_text():
                raise ValueError(f"{arm}: only fib-frame publication may differ from its control")
            receipt["fib_frame"] = {"control": fib_frame, "only_publication_differs": not array_regions}
        native.write_text(text)
        if "      native_init(env);" not in image.read_text():
            raise ValueError(f"{image}: missing native initializer")
        receipt["link"] = self.link(folder / "link", binary, image, native)
        receipt["sha256"] = hashes([src, image, native, binary,
                                    *(p for p in native_dir.glob("*") if p.is_file())])
        return binary, receipt

    def build_witness_driver(self, src, driver_text, *, folder=None, native=None):
        folder = folder or (src.parent / "witness")
        folder.mkdir()
        driver = folder / "driver.ben"
        driver.write_text(driver_text)
        image = driver.with_suffix(".c")
        binary = folder / "driver"
        native_names = src.parent / "suite-native/native-names.txt"
        native = native or (folder.parent / "native-selective.c")
        emit = self.run(folder / "emit", [
            self.vm, self.cwd / "tools/mkimage.ben", driver, "--native", native_names, image,
        ])
        link = self.link(folder / "link", binary, image, native)
        return binary, dict(emit=emit, link=link, sha256=hashes([driver, image, native, binary]))
