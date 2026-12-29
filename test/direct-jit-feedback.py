"""AI-authored matched-image JIT feedback and refusal regression, macOS arm64."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}


def check(path):
    env = dict(ENV, BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1",
               XDG_CACHE_HOME=str(path / "cache"))
    fixture = ROOT / "test/fixtures/direct-jit-feedback.ben"

    def build(name, source=fixture, *flags):
        out = path / name
        subprocess.run([CLI, "build", source, "--dev", "--no-incremental", *flags, "-o", out],
                       cwd=path, env=env, check=True)
        return out

    exe = build("vm")

    def run(binary=exe, n=4, x=2, **settings):
        p = subprocess.run([binary, str(n), str(x)], env=dict(env, BENDER_JIT_REPORT="1", **settings),
                           text=True, capture_output=True, cwd=path, check=True, timeout=30)
        assert p.stdout == f"{n * (x + 8)}\n", p.stdout
        return p.stderr

    training = run(n=512, BENDER_JIT_TRAIN="1")
    profile, = re.findall(r"^jit-profile: (J1:[0-9a-f]{32}:[0-9a-f:]+\.)$", training, re.M)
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
    print("PASS JIT feedback: four cold hits; guards, stale, duplicate, truncated and changed records")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        check(Path(folder))
