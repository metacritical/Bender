"""A single dev observation seeds both cold JIT entry and production AOT planning.

AI-authored by OpenAI GPT-6.2 Astra. For native ARM64 and x86-64 macOS/Linux.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BENDER = ROOT / "build/bender"
FIXTURE = ROOT / "test/fixtures/shared-dev-feedback.ben"
TRAIN = ("512", "3")
ONE = ("1", "4")
OUTSIDE = ("1", "300")

# Use Bender's data reader for both artifacts. Return the recorded argv to
# the harness for an independent VM replay.
READ_OBSERVATION = """
(def path (os/getenv "TEST_OBSERVATION"))
(def [rows] (parse-all (slurp path)))
(def workload (parse (slurp (string path ".workload"))))
(defn row [name]
  (def found (filter |(= name (get-in $ [0 2])) rows))
  (assert (= 1 (length found)) name)
  (def [id info] (first found))
  (assert (= (os/realpath (id 0)) (os/getenv "TEST_SOURCE")))
  (assert (= :vm (info :wpo-training)))
  info)
(def leaf (row "shared-leaf"))
(assert (<= 9 (length (leaf :wpo-words)) 33))
(assert (= (leaf :calls) (scan-number ((workload :argv) 0))))
(assert (some pos? ((row "exchange") :edges)))
(assert (= :auto-pgo (workload :source)))
(assert (true? (workload :replayable)))
(assert (not (workload :has-stdin)))
(assert (all string? [(workload :path-tag) (workload :source-hash) (workload :wpo-checksum)]))
(assert (= (workload :stdout-bytes) (scan-number (os/getenv "TEST_STDOUT_BYTES"))))
(each arg (workload :argv) (print arg))
"""


def shared_counts(log):
    rows = re.findall(r"^shared-jit: (.+)$", log, re.M)
    if not rows:
        return 0, 0
    assert len(rows) == 1, log
    fields = dict(re.findall(r"\b(\w+)=(\d+)\b", rows[0]))
    return int(fields["records"]), int(fields["entries"])


def jit_counts(log):
    match = re.search(r"^auto-jit: compiled=(\d+) entries=(\d+) guard-misses=(\d+)", log, re.M)
    assert match, log
    return tuple(map(int, match.groups()))


def check(base):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    cache = base / "cache"
    env.update(BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(cache),
               BENDER_AUTO_PGO_MIN_CALLS="1")
    source = base / FIXTURE.name
    shutil.copyfile(FIXTURE, source)
    dev, plain, production = (base / name for name in ("dev", "plain", "production"))

    def run(*argv, **settings):
        p = subprocess.run(argv, env={**env, **settings}, cwd=base, stdin=subprocess.DEVNULL,
                           capture_output=True, text=True, timeout=180)
        assert p.returncode == 0, (argv, p.returncode, p.stdout, p.stderr)
        return p

    def build(exe, *flags, **settings):
        p = run(BENDER, "build", source, *flags, "--no-incremental", "-o", exe, **settings)
        return p.stdout + p.stderr

    def oracle(args):
        return run(BENDER, "--no-jit", source, *args, BENDER_NO_PROFILE="1").stdout

    def launch(exe, args, **settings):
        p = run(exe, *args, **settings)
        assert p.stdout == oracle(args), (exe, args, p.stdout, p.stderr)
        return p

    def native(backend, *flags, expected_feedback=None, **settings):
        log = build(production, "--production", "--backend", backend, "--no-jit", *flags,
                    BENDER_WPO_AOT_MACHINE="1", **settings)
        accepted = re.findall(r"WPO feedback accepted (\S+)", log)
        assert accepted == ([expected_feedback] if expected_feedback else []), log
        weights = re.findall(r"^wpo-machine-frame \d+ exchange .* weighted=(\d+)$", log, re.M)
        assert len(weights) == 1 and (int(weights[0]) > 0) == bool(expected_feedback), log
        for args in (TRAIN, ONE, OUTSIDE, ("3", "2")):
            p = launch(production, args, BENDER_JIT_REPORT="1", BENDER_NO_PROFILE="1", **settings)
            assert "auto-jit:" not in p.stderr and "shared-jit:" not in p.stderr, p.stderr
        generated = base / "production-native"
        if backend == "c":
            return (generated / "native.c").read_bytes(), log
        assert re.search(r"^wpo-machine-arm64 \d+ exchange ", log, re.M), log
        # Compare actual instruction bytes; symbols and object headers do not
        # establish whether feedback reached code generation.
        section = "__text" if platform.system() == "Darwin" else ".text"
        obj = generated / "native-arm64.o"
        dump = run("objdump", "-s", "-j", section, obj).stdout
        rows = re.findall(r"^\s*[0-9a-fA-F]+ ((?:[0-9a-fA-F]{8} ?){1,4})", dump, re.M)
        assert rows, dump
        return bytes.fromhex("".join(rows)), log

    def cold_jit(exe, **settings):
        log = launch(exe, ONE, BENDER_JIT_REPORT="1", **settings).stderr
        assert shared_counts(log) == (0, 0) and jit_counts(log)[:2] == (0, 0), log

    build(dev, "--dev", "--shared-pgo")
    directory = cache / "bender/pgo"
    assert not list(directory.glob("wpo-*.jdn"))
    trained = launch(dev, TRAIN)
    profiles = list(directory.glob("wpo-*.jdn"))
    assert len(profiles) == 1, profiles
    profile = profiles[0]
    receipt = run(BENDER, "--no-jit", "-e", READ_OBSERVATION, BENDER_NO_PROFILE="1",
                  TEST_OBSERVATION=str(profile), TEST_SOURCE=str(source),
                  TEST_STDOUT_BYTES=str(len(trained.stdout.encode())))
    recorded = tuple(receipt.stdout.splitlines())
    assert recorded == TRAIN and oracle(recorded) == trained.stdout, recorded

    log = launch(dev, ONE, BENDER_JIT_REPORT="1").stderr
    records, entries = shared_counts(log)
    assert records > 0 and entries == 1 and jit_counts(log)[:2] == (1, 1), log
    log = launch(dev, OUTSIDE, BENDER_JIT_REPORT="1").stderr
    compiled, entries, misses = jit_counts(log)
    assert shared_counts(log) == (records, 0) and compiled == entries == 0 and misses > 0, log

    rebuilt = base / "rebuilt-dev"
    assert f"WPO feedback accepted {profile.name}" in build(rebuilt, "--dev", "--shared-pgo")
    log = launch(rebuilt, ONE, BENDER_JIT_REPORT="1", BENDER_NO_PROFILE="1").stderr
    assert shared_counts(log) == (records, 1), log

    empty = {"XDG_CACHE_HOME": str(base / "empty-cache")}
    cold_jit(dev, BENDER_NO_PROFILE="1", **empty)
    race = base / "race-cache"
    race_args = ("32768", "3")
    expected = oracle(race_args)
    with ThreadPoolExecutor(max_workers=6) as pool:
        runs = [pool.submit(run, dev, *race_args, BENDER_JIT_REPORT="1", XDG_CACHE_HOME=str(race))
                for _ in range(6)]
        results = [future.result() for future in runs]
    assert all(p.stdout == expected for p in results)
    # Only the writer defers JIT startup. The others can use ordinary warmup.
    assert sum("auto-jit:" not in p.stderr for p in results) == 1, [p.stderr for p in results]
    published = race / "bender/pgo"
    assert list(published.glob("*.jdn")) == [published / profile.name]
    assert list(published.glob("*.workload")) == [published / (profile.name + ".workload")]
    assert not list(published.glob("*.pending*"))
    log = launch(dev, ONE, BENDER_JIT_REPORT="1", XDG_CACHE_HOME=str(race)).stderr
    assert shared_counts(log) == (records, 1), log

    # The ordinary dev build neither consumes this cache nor requires it to
    # warm up naturally at the same call site.
    build(plain, "--dev")
    cold_jit(plain)
    log = launch(plain, TRAIN, BENDER_JIT_REPORT="1").stderr
    assert shared_counts(log) == (0, 0) and jit_counts(log)[1] > 0, log

    hot, _ = native("c", "--shared-pgo", expected_feedback=profile.name)
    if platform.machine().lower() in ("aarch64", "arm64"):
        backend = "direct"
        hot, _ = native(backend, "--shared-pgo", expected_feedback=profile.name)
    else:
        backend = "c"
        print("SKIP direct ARM64 object checks on x86-64; exercising C AOT and JIT")
    cold, _ = native(backend, "--no-pgo")
    assert hot != cold, f"trained exchange emitted unchanged {backend} code"
    assert native(backend, "--shared-pgo", **empty)[0] == cold
    assert native(backend)[0] == cold  # Ordinary production uses its own feedback namespace.

    # Change valid JDN bytes while leaving the paired receipt untouched.
    # An intact prefix must not seed either consumer after the checksum fails.
    bad = base / "invalid-cache"
    shutil.copytree(cache, bad)
    with (bad / profile.relative_to(cache)).open("ab") as stream:
        stream.write(b" \n")
    invalid = {"XDG_CACHE_HOME": str(bad)}
    cold_jit(dev, **invalid)
    code, log = native(backend, "--shared-pgo", **invalid)
    assert code == cold and "WPO feedback rejected" in log, log

    # Keep function names, line numbers, source size and mtime unchanged.
    # The live cache is still the original, valid observation.
    before = source.stat()
    text = source.read_text()
    changed = text.replace("((leaves 0) x 2)", "((leaves 0) x 5)")
    assert changed != text and len(changed) == len(text)
    source.write_text(changed)
    os.utime(source, ns=(before.st_atime_ns, before.st_mtime_ns))
    _, log = native(backend, "--shared-pgo")
    assert "WPO feedback rejected" in log and "stale source" in log, log
    build(dev, "--dev", "--shared-pgo")
    cold_jit(dev, BENDER_NO_PROFILE="1")
    print("PASS shared dev feedback: single-writer VM training, first-call JIT, guarded refusal, "
          "cross-output AOT planning, cold and stale fallback")


if __name__ == "__main__":
    if (platform.system() not in ("Darwin", "Linux") or
            platform.machine().lower() not in ("arm64", "aarch64", "x86_64", "amd64")):
        raise SystemExit("shared-dev-feedback requires native macOS/Linux on ARM64 or x86-64")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        check(Path(folder))
