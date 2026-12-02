"""AI-authored policy, storage, and cross-process native replay checks."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch


def blob(label=b""):
    """A bounded test payload that passes the storage (not dyld) type check."""
    return struct.pack("<8I", 0xfeedfacf, 0x0100000c, 0, 6, 0, 0, 0, 0) + label


def envelope(cache, key, data, deps=()):
    return (cache._json(dict(schema=cache.SCHEMA, key=key, size=len(data),
                             sha256=hashlib.sha256(data).hexdigest(), deps=deps,
                             deps_sha256=cache.sha(cache._json(deps)))) + b"\n" + data)


def private_write(path, data):
    path.write_bytes(data)
    path.chmod(0o600)


def storage(cache, root, package):
    base = root / "storage"
    base.mkdir(mode=0o700)
    path = base / cache.STORE
    artifact = root / "selected.dylib"
    artifact.write_bytes(blob(b"first"))
    keys = [str(i) * 64 for i in range(1, 8)]
    entry = lambda key: path / (key + ".cache")
    foreign_pending = base / cache.PENDING
    foreign_entry = base / entry(keys[0]).name
    foreign_data = envelope(cache, keys[0], blob(b"foreign data with valid manifest"))
    private_write(foreign_pending, b"unrelated pending file")
    private_write(foreign_entry, foreign_data)
    with cache.ArtifactCache(base, package) as store:
        store.directory = cache._open_store(base)
        store.key = keys[0]
        assert store._publish(artifact)
        payload, token, _ = cache._read_entry(store.directory, store.name, store.key)
        assert payload == artifact.read_bytes()
        assert token[1] != artifact.stat().st_ino
        assert not store._publish(artifact)
        artifact.unlink()

        # A private job receives verified bytes in a different inode. Cache
        # replacement after copying is immaterial and is not evicted by a
        # rejection of the earlier candidate.
        with patch.object(cache, "Recipe", return_value=SimpleNamespace(key=store.key, verify=lambda _: None)):
            with cache._locked(store.directory), cache.ArtifactCache(base, package) as busy:
                assert not busy.restore(b"unit", artifact) and busy.status == "unavailable"
                assert not artifact.exists() and entry(store.key).is_file()
            with cache.ArtifactCache(base, package) as reader:
                assert reader.restore(b"unit", artifact)
                assert artifact.stat().st_ino != entry(store.key).stat().st_ino
                replacement = root / "replacement"
                private_write(replacement, envelope(cache, store.key, blob(b"second")))
                replacement.replace(entry(store.key))
                assert artifact.read_bytes() == payload
                reader.reject()
                assert entry(store.key).is_file()

            # Growing after fstat/manifest read is rejected, not copied even
            # to the scratch job. Reading remains capped at expected + 1.
            artifact.unlink()
            read_data = cache._read_data

            def grow(stream, size):
                with entry(store.key).open("ab") as fd:
                    fd.write(b"x")
                return read_data(stream, size)

            with cache.ArtifactCache(base, package) as reader, patch.object(cache, "_read_data", grow):
                assert not reader.restore(b"unit", artifact) and reader.status == "invalid"
                assert not artifact.exists() and not entry(store.key).exists()

            for kind in ("symlink", "hardlink", "fifo", "mode", "oversize", "manifest"):
                outside = root / "outside"
                private_write(outside, envelope(cache, store.key, payload))
                candidate = entry(store.key)
                if kind == "symlink":
                    candidate.symlink_to(outside)
                elif kind == "hardlink":
                    os.link(outside, candidate)
                elif kind == "fifo":
                    os.mkfifo(candidate, 0o600)
                elif kind == "mode":
                    private_write(candidate, outside.read_bytes())
                    candidate.chmod(0o620)
                elif kind == "oversize":
                    private_write(candidate, b"x")
                    with candidate.open("r+b") as fd:
                        fd.truncate(cache.MAX_DYLIB + cache.MAX_MANIFEST + 1)
                else:
                    private_write(candidate, b"{" * (cache.MAX_MANIFEST + 1) + b"\n" + payload)
                with cache.ArtifactCache(base, package) as reader:
                    assert not reader.restore(b"unit", artifact) and reader.status == "invalid", kind
                    assert not artifact.exists() and not candidate.exists(), kind
                    assert outside.read_bytes() == envelope(cache, store.key, payload), kind
        private_write(artifact, blob(b"quota"))
        private_write(path / "unrelated", b"leave me alone")
        private_write(path / cache.PENDING, b"killed writer")
        with patch.object(cache, "MAX_ENTRIES", 2):
            for key in keys[:3]:
                store.key = key
                assert store._publish(artifact)
            assert len(list(path.glob("*.cache"))) == 2
            assert not (path / cache.PENDING).exists()
        amount = len(envelope(cache, keys[3], artifact.read_bytes()))
        with patch.object(cache, "MAX_BYTES", amount):
            store.key = keys[3]
            assert store._publish(artifact)
        assert list(path.glob("*.cache")) == [entry(keys[3])]
        assert (path / "unrelated").read_bytes() == b"leave me alone"
        assert foreign_pending.read_bytes() == b"unrelated pending file"
        assert foreign_entry.read_bytes() == foreign_data

    # Independent processes publish the same key after a barrier. A busy
    # writer may fail soft instead of waiting; exactly one renames its stage.
    rd, wr = os.pipe()
    children = []
    for _ in range(4):
        pid = os.fork()
        if not pid:
            os.close(wr)
            rc = 3
            try:
                os.read(rd, 1)
                with cache.ArtifactCache(base, package) as writer:
                    writer.directory = cache._open_store(base)
                    writer.key = keys[4]
                    rc = 0 if writer._publish(artifact) else 1
            except BlockingIOError:
                rc = 2
            finally:
                os._exit(rc)
        children.append(pid)
    os.close(rd)
    os.close(wr)
    codes = [os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1]) for pid in children]
    assert codes.count(0) == 1 and all(rc in (0, 1, 2) for rc in codes), codes
    assert entry(keys[4]).read_bytes() == envelope(cache, keys[4], artifact.read_bytes())
    assert not (path / cache.PENDING).exists()

    unsafe = root / "unsafe"
    unsafe.mkdir(mode=0o700)
    symlink = root / "storage-symlink"
    symlink.symlink_to(path, target_is_directory=True)
    with patch.object(cache, "Recipe", return_value=SimpleNamespace(key=keys[3], verify=lambda _: None)):
        def refuses(p):
            with cache.ArtifactCache(p, package) as reader:
                assert not reader.restore(b"unit", root / "refused")
                assert reader.status == "unavailable", p

        refuses(symlink)
        refuses(symlink / "nested")
        unsafe.chmod(0o720)
        refuses(unsafe / "nested")
        unsafe.chmod(0o750)
        refuses(unsafe)
        unsafe.chmod(0o700)
        subprocess.run(["/bin/chmod", "+a", "everyone allow list,search,add_file", unsafe], check=True)
        refuses(unsafe)
        subprocess.run(["/bin/chmod", "-N", unsafe], check=True)

        # An unrelated directory colliding with our reserved name is not
        # adopted. Even matching .pending and hex.cache names are untouched.
        collision = root / "collision"
        collision.mkdir(mode=0o700)
        reserved = collision / cache.STORE
        reserved.mkdir(mode=0o700)
        pending = reserved / cache.PENDING
        old_entry = reserved / entry(keys[3]).name
        private_write(pending, b"not our pending file")
        private_write(old_entry, foreign_data)
        refuses(collision)
        assert {p.name for p in reserved.iterdir()} == {pending.name, old_entry.name}
        private_write(reserved / cache.MARKER, b"unrelated marker")
        refuses(collision)
        assert pending.read_bytes() == b"not our pending file" and old_entry.read_bytes() == foreign_data
        assert (reserved / cache.MARKER).read_bytes() == b"unrelated marker"


def key_invalidation(cache, root):
    recipe_module = sys.modules[cache.Recipe.__module__]
    package = root / "key-package"
    include = package / "include"
    include.mkdir(parents=True)
    for name in ("bender.h", "benderconf.h", "desktop-unit.h"):
        (include / name).write_bytes(b"header")
    host = package / "host"
    host.write_bytes(b"runtime linked into host")
    tool = root.resolve() / "toolchain"
    clang, ld, sdk, resource = [tool / name for name in ("clang", "ld", "sdk", "resource")]
    for directory in (sdk / "usr/include", sdk / "usr/lib", resource / "include", resource / "lib"):
        directory.mkdir(parents=True)
    for binary in (clang, ld):
        binary.write_bytes(b"executable")
        binary.chmod(0o700)
    (sdk / "SDKSettings.json").write_bytes(b"settings")
    selection = package / "toolchain.json"
    pins = dict(format=1, clang=str(clang), ld=str(ld), sdk=str(sdk), resource=str(resource))
    selection.write_text(json.dumps(pins))

    def recipe(data=b"exact emitted source\nwrapper"):
        return cache.Recipe(data, package, root, cache._token(host.stat()), cache.SCHEMA)

    with patch.object(subprocess, "run", side_effect=AssertionError("runtime selector invoked")):
        original = recipe().key
        replacement = tool / "different-ld"
        shutil.copy2(ld, replacement)
        selection.write_text(json.dumps(dict(pins, ld=str(replacement))))
        assert recipe().key != original
        selection.write_text(json.dumps(pins))
        assert recipe().key == original

        assert recipe(b"exact emitted source \nwrapper").key != original
        assert recipe(b"exact emitted source\nwrapper ").key != original
        with patch.object(cache.child, "_FLAGS", (*cache.child._FLAGS, "-DTEST_CHANGED=1")):
            assert recipe().key != original
        for name in ("bender.h", "benderconf.h", "desktop-unit.h"):
            header = include / name
            header.write_bytes(b"changed header")
            assert recipe().key != original
            header.write_bytes(b"header")
        host.write_bytes(b"different host")
        assert recipe().key != original
        host.write_bytes(b"runtime linked into host")
        assert recipe().key == original
        ld_mtime = ld.parent.stat().st_mtime_ns
        ld.write_bytes(b"new linker")  # Changes file identity with identical selected paths.
        assert ld.parent.stat().st_mtime_ns == ld_mtime and recipe().key != original
        changed_linker = recipe().key
        (sdk / "SDKSettings.json").write_bytes(b"new SDK selection")
        assert recipe().key != changed_linker

        # Model the actual Clang depfile and ld records from a pinned compile.
        # A nested header's in-place modification leaves its parent mtime and
        # the recipe's search shape unchanged; the concrete closure rejects it.
        nested = sdk / "usr/include/nested"
        nested.mkdir()
        header = nested / "active.h"
        stub = sdk / "usr/lib/libSystem.tbd"
        missing = sdk / "usr/lib/libSystem.dylib"
        header.write_bytes(b"header bytes")
        stub.write_bytes(b"stub bytes")
        state = recipe()
        snapshot = state.compiler_input().include
        work = root / ".compile-synthetic"
        work.mkdir()
        (work / "headers.d").write_text(f"unit: unit.c {snapshot / 'bender.h'} {header}\n")
        (work / "link.dep").write_bytes(
            b"\x00@(#)PROGRAM:ld synthetic\n\0" + b"\x10" + os.fsencode(work / "unit-object.o") + b"\0"
            + b"\x10" + os.fsencode(stub) + b"\0" + b"\x11" + os.fsencode(missing) + b"\0\x40unit.dylib\0")
        deps = state.capture(work / "unit.dylib")
        state.verify(deps)
        before = nested.stat().st_mtime_ns
        header.write_bytes(b"changed bytes")  # same size, same inode
        assert nested.stat().st_mtime_ns == before and recipe().key == state.key

        def refuses(operation):
            try:
                operation()
            except cache.Unusable:
                return
            raise AssertionError("stale compiler dependencies were accepted")

        refuses(lambda: state.capture(work / "unit.dylib"))
        refuses(lambda: state.verify(deps))
        current = recipe()
        header_digest, _ = current._identify(str(header), True, recipe_module.MAX_INPUT_BYTES, None)
        updated = [[name, header_digest if name == str(header) else digest] for name, digest in deps]
        current.verify(updated)
        missing.write_bytes(b"new search result")
        refuses(lambda: current.verify(updated))


def live(exe, cache, runner, root):
    package = exe.parent / "desktop-jit"
    repo = Path(__file__).resolve().parents[2]
    launch = runner["launch"]
    real = runner["compile_unit"]
    source = root / "user.ben"
    poly = (repo / "examples/desktop-jit/polynomial.ben").read_text()
    source.write_text(poly)
    path = root / "live-cache"
    fresh = root / "independent-cache"
    store = path / cache.STORE
    args = SimpleNamespace(file=source, threshold=2, calls=7, numbers=["2", "3"], cache_dir=path)

    def no_cc(*_):
        raise AssertionError("compiler invoked when no compiler is allowed")

    def failed(*_):
        raise runner["CompileError"]("simulated compiler failure")

    def invoke(compiler=real):
        return launch(args, compiler)

    def cli(cache_path, *, hostile_env=False, expect_failure=False):
        env = dict(os.environ, BENDER_JIT="clang")
        if hostile_env:
            public_tmp = root / "public-tmp"
            public_tmp.mkdir()
            public_tmp.chmod(0o777)
            env.update(DEVELOPER_DIR="/nonexistent", SDKROOT="/nonexistent", TOOLCHAINS="nonexistent",
                       CPATH="/nonexistent", MACOSX_DEPLOYMENT_TARGET="99.9", TMPDIR=str(public_tmp))
        proc = subprocess.run(
            [exe, "--cache-dir", cache_path, "--threshold", "3", "--calls", "7", source, "2", "3"],
            env=env, capture_output=True, check=not expect_failure)
        return proc if expect_failure else json.loads(proc.stdout)

    def native(result, threshold, cache_status, cc):
        assert result["status"] == "installed" and result["cache_status"] == cache_status, result
        assert result["first_native_call"] == threshold + 1 and result["compiler_invocations"] == cc, result
        assert result["entries"] == result["native_return_exits"] == 7 - threshold, result

    def quiet(result, status, cache_status):
        assert result["status"] == status and result["cache_status"] == cache_status, result
        assert result["first_native_call"] == result["entries"] == result["native_return_exits"] == 0, result
        assert not result["cache_published"], result

    for mode, calls, status, cache_status in (
            ("", 7, "off", "disabled"), ("unknown", 7, "unsupported-backend", "disabled"),
            ("clang", 1, "cold", "not-requested")):
        args.calls = calls
        with patch.dict(os.environ, BENDER_JIT=mode):
            result = invoke(no_cc)
            quiet(result, status, cache_status)
            assert result["compiler_invocations"] == 0 and result["cache_key"] is None, result
            assert not path.exists()

    args.calls = 7
    bad_tmp = root / "unsafe-tmp"
    bad_tmp.mkdir()
    bad_tmp.chmod(0o777)
    for options in ({"side_effect": OSError("forced confstr failure")}, {"return_value": str(bad_tmp)}):
        with patch.object(cache.os, "confstr", **options), patch.dict(os.environ, TMPDIR=str(bad_tmp)), \
                patch.object(cache.tempfile, "tempdir", str(bad_tmp)), patch.object(cache.ArtifactCache, "restore", no_cc):
            unavailable = invoke(no_cc)
        quiet(unavailable, "off", "unavailable")
        assert unavailable["load_lookup_ms"] == 0 and unavailable["compiler_invocations"] == 0
        assert not path.exists() and not list(bad_tmp.iterdir())

    # The launcher accepted the initial job, but its mode changed before
    # the live compile rendezvous. The current owner must receive "failed",
    # without consulting cache identity, compiling, loading or restarting.
    checks = 0
    open_directory = cache._open_directory

    def reject_only_at_request(p, **options):
        nonlocal checks
        if Path(p).name.startswith("bender-desktop-jit-"):
            checks += 1
            if checks == 2:
                Path(p).chmod(0o777)
        return open_directory(p, **options)

    with patch.object(cache, "_open_directory", reject_only_at_request), \
            patch.object(cache, "Recipe", no_cc), patch.object(subprocess, "Popen", wraps=subprocess.Popen) as spawn:
        unsafe_job = invoke(no_cc)
    quiet(unsafe_job, "compiler-unavailable", "unavailable")
    assert checks == 2 and spawn.call_count == 1 and not path.exists(), unsafe_job
    assert unsafe_job["compiler_invocations"] == 0 and unsafe_job["load_lookup_ms"] == 0, unsafe_job
    assert unsafe_job["cache_key"] is unsafe_job["cache_lookup_ms"] is unsafe_job["compile_link_ms"] is None

    args.cache_dir = None
    uncached = invoke()
    native(uncached, 2, "disabled", 1)
    assert uncached["cache_key"] is uncached["cache_lookup_ms"] is uncached["cache_publish_ms"] is None
    assert not uncached["cache_published"], uncached
    args.cache_dir = path
    source.write_text("(fn [x y] (if (> x y) (* x y) (+ x y)))")
    quiet(invoke(no_cc), "emitter-refusal", "not-requested")
    assert not path.exists()
    source.write_text(poly)
    failure = invoke(failed)
    quiet(failure, "compiler-unavailable", "miss")
    assert failure["compiler_invocations"] == 1 and not list(store.glob("*.cache")), failure

    def bad_image(unit, parent, include):
        output = parent / "failed-signing-or-load.dylib"
        output.write_bytes(blob(b"incomplete compiler output"))
        return output

    unloaded = invoke(bad_image)
    quiet(unloaded, "load-failed", "miss")
    assert unloaded["compiler_invocations"] == 1 and not list(store.glob("*.cache")), unloaded

    # A changed configuration during compilation cannot publish the old key.
    flags = cache.child._FLAGS

    def stale(*build):
        output = real(*build)
        cache.child._FLAGS = (*flags, "-DCHANGED_MID_JOB")
        return output

    with patch.object(cache.child, "_FLAGS", flags):
        stale_result = invoke(stale)
    native(stale_result, 2, "miss", 1)
    assert not stale_result["cache_published"] and not list(store.glob("*.cache")), stale_result

    # Change the package after lookup. The actual child must build against the
    # private snapshot (it still installs), but the old recipe cannot publish.
    sidecar = root / "header-change-sidecar"
    sidecar.mkdir()
    shutil.copyfile(package / "host", sidecar / "host")
    (sidecar / "host").chmod(0o700)
    (sidecar / "tools").symlink_to(package / "tools", target_is_directory=True)
    shutil.copytree(package / "include", sidecar / "include")
    shutil.copyfile(package / "toolchain.json", sidecar / "toolchain.json")
    live_header = sidecar / "include/desktop-unit.h"
    expected_header = live_header.read_bytes()

    def change_header(unit, parent, command):
        assert isinstance(command, cache.child.PinnedCompile)
        assert command.include != live_header.parent
        live_header.write_bytes(b"#error do not compile from the live package header\n")
        assert (command.include / live_header.name).read_bytes() == expected_header
        return real(unit, parent, command)

    with patch.dict(launch.__globals__, PACKAGE=sidecar):
        midway = invoke(change_header)
    native(midway, 2, "miss", 1)
    assert not midway["cache_published"] and not list(store.glob("*.cache")), midway

    live_header.write_bytes(expected_header)
    (sidecar / "toolchain.json").unlink()

    def only_uncached(unit, parent, command):
        assert command == sidecar / "include", command
        return real(unit, parent, command)

    with patch.dict(launch.__globals__, PACKAGE=sidecar):
        missing_pin = invoke(only_uncached)
    native(missing_pin, 2, "unavailable", 1)
    assert missing_pin["cache_key"] is None and not missing_pin["cache_published"] and not list(store.glob("*.cache"))

    captured = root / "capture.c"

    def save(unit, *build):
        captured.write_bytes(unit)
        return real(unit, *build)

    cold = invoke(save)
    native(cold, 2, "miss", 1)
    assert cold["cache_published"] and cold["number_bits"] == struct.pack(">d", 21).hex(), cold
    key = cold["cache_key"]
    entry = store / (key + ".cache")
    hit = invoke(no_cc)
    native(hit, 2, "hit", 0)
    assert hit["cache_key"] == key and hit["number_bits"] == cold["number_bits"], hit
    assert hit["compile_link_ms"] is hit["cache_publish_ms"] is None and hit["cache_lookup_ms"] >= 0, hit

    # Separate OS processes: fresh VM history (including threshold/counters)
    # is identical with or without prior cached code. User env cannot select
    # a different clang/SDK than the clean compiler child.
    warm = cli(path, hostile_env=True)
    virgin = cli(fresh)
    warm_no_cc = json.loads(subprocess.check_output(
        [sys.executable, "-I", "-c", """
import json, runpy, subprocess, sys
from types import SimpleNamespace
def forbidden(*a, **kw):
    raise AssertionError(f"unexpected compiler or selector on a hit: {a!r}")
runner = runpy.run_path(sys.argv[1])
original = subprocess.Popen
children = []
def only_host(argv, *a, **kw):
    assert argv[0] == str(runner["PACKAGE"] / "host") and not children, argv
    children.append(argv[0])
    return original(argv, *a, **kw)
subprocess.Popen = only_host
subprocess.run = forbidden
args = SimpleNamespace(file=sys.argv[2], cache_dir=sys.argv[3],
                       threshold=3, calls=7, numbers=["2", "3"])
print(json.dumps(runner["launch"](args, forbidden)))
assert len(children) == 1, children
""", exe, source, path]))
    native(warm, 3, "hit", 0)
    native(warm_no_cc, 3, "hit", 0)
    native(virgin, 3, "miss", 1)
    for field in ("cache_key", "number_bits", "first_native_call", "entries", "ops", "native_return_exits"):
        assert warm[field] == warm_no_cc[field] == virgin[field], (field, warm, warm_no_cc, virgin)

    with patch.object(cache.child, "_FLAGS", (*flags, "-DCHANGED_CONFIG")):
        changed = invoke(failed)
        quiet(changed, "compiler-unavailable", "miss")
        assert changed["cache_key"] != key and changed["compiler_invocations"] == 1, changed

    source.write_text(poly.replace("(* x y)", "(* y y)"))
    changed = cli(path)
    native(changed, 3, "miss", 1)
    assert changed["cache_key"] != key and changed["number_bits"] != cold["number_bits"], changed
    wrong = (store / (changed["cache_key"] + ".cache")).read_bytes().split(b"\n", 1)[1]
    source.write_text(poly)

    # Even correct integrity metadata cannot substitute for the live
    # bytecode and descriptor verification in a fresh host.
    good = entry.read_bytes()
    deps = json.loads(good.split(b"\n", 1)[0])["deps"]
    assert any(name.endswith("/include/math.h") and digest is not None for name, digest in deps), deps
    assert any(name.endswith("/lib/libSystem.tbd") and digest is not None for name, digest in deps), deps
    private_write(entry, envelope(cache, key, wrong, deps))
    rejected = invoke(no_cc)
    quiet(rejected, "descriptor-refusal", "rejected")
    assert rejected["compiler_invocations"] == 0 and not entry.exists(), rejected

    private_write(entry, envelope(cache, key, blob(b"not a mapped dylib"), deps))
    rejected = invoke(no_cc)
    quiet(rejected, "load-failed", "rejected")
    assert rejected["compiler_invocations"] == 0 and not entry.exists(), rejected

    # Keep authentic words, constants and ABI; change only native execution
    # just before the leaf's return boundary. Neither failure can be hidden
    # by running the source again in an interpreter-only process.
    unit = captured.read_bytes()
    boundary = b"NX_BOUNDARY(6);"
    assert unit.count(boundary) == 1
    for fault, diagnostic in (
            (b"s[2] = bender_wrap_number(42.0);", b"result differed from interpreter"),
            (b"__builtin_trap();", b"(signal ")):
        fatal = real(unit.replace(boundary, fault + b"\n" + boundary), root, package / "include")
        private_write(entry, envelope(cache, key, fatal.read_bytes(), deps))
        failed_run = cli(path, expect_failure=True)
        assert failed_run.returncode == 1 and not failed_run.stdout, failed_run
        assert b"host failed after receiving a JIT artifact" in failed_run.stderr, failed_run
        assert diagnostic in failed_run.stderr and not entry.exists(), failed_run
        rebuilt = cli(path)
        native(rebuilt, 3, "miss", 1)
        assert rebuilt["cache_published"] and rebuilt["number_bits"] == cold["number_bits"], rebuilt

    private_write(entry, good[:-1] + bytes([good[-1] ^ 1]))
    repaired = invoke()
    native(repaired, 2, "invalid", 1)
    assert repaired["cache_published"], repaired
    entry.unlink()
    rebuilt = invoke()
    native(rebuilt, 2, "miss", 1)
    assert rebuilt["cache_published"], rebuilt

    testpkg = root / "aot-sidecar"
    testpkg.mkdir()
    for name in ("include", "tools"):
        (testpkg / name).symlink_to(package / name, target_is_directory=True)
    subprocess.run(["/usr/bin/clang", "-O2", "-fPIC", "-std=c99", "-fno-fast-math", "-fwrapv",
                    "-ffp-contract=off", "-DBENDER_NATIVE_EXECUTORS", "-DDESKTOP_JIT_TEST_AOT",
                    "-I", package / "include", "-I", repo / "src/core", repo / "tools/desktop-jit/host.c",
                    package / "runtime.o", "-Wl,-export_dynamic", "-lm", "-lpthread",
                    captured, "-o", testpkg / "host"], check=True)
    before = set(store.iterdir())
    with patch.dict(launch.__globals__, PACKAGE=testpkg), patch.object(cache.ArtifactCache, "restore", no_cc):
        aot = invoke(no_cc)
    quiet(aot, "aot-priority", "not-requested")
    assert aot["aot_entries"] == "7" and aot["number_bits"] == cold["number_bits"], aot
    assert aot["compiler_invocations"] == 0 and set(store.iterdir()) == before, aot


if __name__ == "__main__":
    exe = Path(sys.argv[1]).resolve()
    runner = runpy.run_path(str(exe))
    cache = sys.modules[runner["ArtifactCache"].__module__]
    with tempfile.TemporaryDirectory(prefix="jit-cache-tests-") as directory:
        # Keep the /var spelling to exercise the standard Darwin TMPDIR alias.
        root = Path(directory)
        storage(cache, root, exe.parent / "desktop-jit")
        key_invalidation(cache, root)
        with patch.dict(os.environ, BENDER_JIT="clang"):
            live(exe, cache, runner, root)
    print("desktop JIT cache: private storage, invalidation, concurrency, native replay and fallback passed")
