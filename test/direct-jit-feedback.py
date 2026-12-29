"""AI-authored matched-image leaf and counted-loop JIT feedback, macOS arm64."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}


def profile_from(log):
    profiles = re.findall(r"^jit-profile: (J1:[0-9a-f]{32}(?::[0-9a-f]+)+\.)$", log, re.M)
    assert len(profiles) == 1, log
    return profiles[0]


def vector_counts(log):
    row = re.search(r"^direct-vector-update: entries=(\d+) iterations=(\d+)$", log, re.M)
    assert row, log
    return tuple(map(int, row.groups()))


def check_mixed_profile(run):
    hot = run(n=1024, layout="f64", BENDER_JIT_TRAIN="1")
    profile = profile_from(hot)
    version, uuid, *records = profile[:-1].split(":")
    assert sorted(record[:2] for record in records) == ["00", "02"], hot
    assert "auto-jit: compiled=2 " in hot and vector_counts(hot)[1] > 0, hot

    cold = run(layout="f64")
    assert "auto-jit: compiled=0 entries=0 " in cold and vector_counts(cold) == (0, 0), cold

    seeded = run(layout="f64", BENDER_JIT_PROFILE=profile)
    assert "jit-feedback: records=2 matches=2 rejected=0" in seeded, seeded
    assert "auto-jit: compiled=2 entries=5 " in seeded, seeded
    assert "jit-seeded: entries=5\n" in seeded, seeded
    # One bytecode iteration reaches the first backedge; native runs the last three.
    assert vector_counts(seeded) == (1, 3), seeded

    # Identical instructions on a live integer vector must fall back. The leaf still runs.
    refused = run(layout="s32", BENDER_JIT_PROFILE=profile)
    assert "jit-feedback: records=2 matches=1 rejected=0" in refused, refused
    assert "auto-jit: compiled=1 entries=4 " in refused and vector_counts(refused) == (0, 0), refused
    assert "jit-seeded: entries=4\n" in refused, refused

    # Prove the complete first record is usable by itself. A partial second
    # record must invalidate the whole profile, including that first record.
    prefix = f"{version}:{uuid}:{records[0]}"
    complete = run(layout="f64", BENDER_JIT_PROFILE=prefix + ".")
    assert "jit-feedback: records=1 matches=1 rejected=0" in complete, complete
    assert "auto-jit: compiled=1 " in complete, complete
    truncated = run(layout="f64", BENDER_JIT_PROFILE=f"{prefix}:{records[1][:-1]}")
    assert "jit-feedback: records=0 matches=0 rejected=1" in truncated, truncated
    assert "auto-jit: compiled=0 entries=0 " in truncated and vector_counts(truncated) == (0, 0), truncated

    # All calls and backedges are below normal warmup, even across the workers.
    # A racing worker can match before another worker wins publication.
    workers = 4
    race = run(n=16, layout="f64", workers=workers, BENDER_JIT_PROFILE=profile)
    feedback = re.search(r"^jit-feedback: records=2 matches=(\d+) rejected=0$", race, re.M)
    published = re.search(r"^auto-jit: compiled=2 entries=(\d+) .* worker-entries=(\d+) ",
                          race, re.M)
    assert feedback and 2 <= int(feedback[1]) <= 2 * workers, race
    assert published and published[1] == published[2], race
    assert f"jit-seeded: entries={published[1]}\n" in race, race
    entries, iterations = vector_counts(race)
    assert 0 < entries < int(published[2]) and iterations > 0, race

    trained_by_workers = run(n=1024, layout="f64", workers=workers, BENDER_JIT_TRAIN="1")
    assert profile_from(trained_by_workers) == profile, trained_by_workers


def check(path, commit_fallback):
    env = dict(ENV, BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1",
               XDG_CACHE_HOME=str(path / "cache"))
    fixture = ROOT / "test/fixtures/direct-jit-feedback.ben"

    def build(name, source=fixture, *flags):
        out = path / name
        subprocess.run([CLI, "build", source, "--dev", "--no-incremental", *flags, "-o", out],
                       cwd=path, env=env, check=True)
        return out

    exe = build("vm")

    def run(binary=exe, n=4, x=2, layout="leaf", workers=1, **settings):
        controls = dict(env, BENDER_JIT_REPORT="1", BENDER_TIMESLICE="0",
                        BENDER_JIT_VECTOR_UPDATE="0" if layout == "leaf" else "1")
        p = subprocess.run([binary, str(n), str(x), layout, str(workers)],
                           env={**controls, **settings},
                           text=True, capture_output=True, cwd=path, check=True, timeout=30)
        expected = []
        for value in range(x, x + workers):
            total = n * (value + 8)
            stored = value + n
            expected.append(str(total) if layout == "leaf"
                            else f"{total} {n} {stored - 1} {stored} {stored}")
        assert p.stdout == "\n".join(expected) + "\n", p.stdout
        return p.stderr

    if commit_fallback:
        # This runtime intentionally omits direct-JIT bindings. Even without
        # DIRECT_JIT_LOOPS the public header must not request loop symbols.
        assert "#define BENDER_JIT_LOOP_PROBE" not in (ROOT / "build/bender.h").read_text()
        log = run(n=1024, layout="f64", BENDER_JIT_TRAIN="1", BENDER_JIT_LOOPS="1")
        assert not re.search(r"^direct-|^jit-profile:|^jit-feedback:", log, re.M), log
        assert "auto-jit:" not in log or "compiled=0 entries=0 " in log, log
        print("PASS commit-probe launcher: VM result, no direct entries or feedback")
        return
    training = run(n=512, BENDER_JIT_TRAIN="1")
    assert "jit-seeded: entries=0\n" in training, training
    profile = profile_from(training)
    assert "compiled=0 entries=0" in run()
    seeded = run(BENDER_JIT_PROFILE=profile)
    assert "compiled=1 entries=4" in seeded and "matches=1 rejected=0" in seeded, seeded
    refused = run(x=300, BENDER_JIT_PROFILE=profile)
    assert "compiled=0 entries=0" in refused and "matches=0 rejected=0" in refused
    assert not run(BENDER_JIT_PROFILE=profile, BENDER_JIT="off")
    assert not run(build("hard", fixture, "--no-jit"), BENDER_JIT_PROFILE=profile)
    changed = path / "different.ben"
    changed.write_text(fixture.read_text().replace("(print total)", '(print (string total))'))
    assert "rejected=1" in run(build("other", changed), BENDER_JIT_PROFILE=profile)
    for malformed in (profile[:35], profile[:-1], profile[:-2] + ".", profile + ":", profile[:-1] + profile[35:],
                      profile[:36] + "ff" + profile[38:], "", "J2" + profile[2:]):
        rejected = run(BENDER_JIT_PROFILE=malformed)
        assert "records=0 matches=0 rejected=1" in rejected and "compiled=0 entries=0" in rejected
    altered = profile[:-2] + ("0" if profile[-2] != "0" else "1") + "."
    assert "matches=0 rejected=0" in run(BENDER_JIT_PROFILE=altered)
    check_mixed_profile(run)
    print("PASS JIT feedback: seeded leaf and counted vector update, refusal, atomic parsing and worker publication")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--commit-fallback", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        check(Path(folder), args.commit_fallback)
