"""AI-authored isolated release history and CI boundary checks."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

repo = Path.cwd()
import runpy
pin = runpy.run_path(str(repo / "scripts/pin-homebrew.py"))["pin"]
fixture = 'tag:      "v1.9.0",\n      revision: "' + "a" * 40 + '"'
updated = pin(fixture, "v1.10.0", "b" * 40)
assert updated == fixture.replace("v1.9.0", "v1.10.0").replace("a" * 40, "b" * 40)
assert pin(updated, "v1.10.0", "b" * 40) == updated
assert pin(updated, "v1.9.0", "a" * 40) == updated
for tag, rev in [("v1.10.0", "a" * 40), ("v2.0.0-rc.1", "a" * 40), ("v2.0.0", "abc")]:
    try:
        pin(updated, tag, rev)
    except ValueError:
        continue
    raise AssertionError(tag)
script = repo / "scripts/bender-version.py"
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for file in ["src/conf/benderconf.h", "meson.build", "README.md"]:
        (root / file).parent.mkdir(exist_ok=True, parents=True)
        shutil.copy(repo / file, root / file)

    def git(*args):
        return subprocess.check_output(["git", *args], cwd=root, text=True).strip()

    git("init", "-q", "-b", "master")
    git("config", "user.name", "Fixture")
    git("config", "user.email", "fixture@example.org")
    git("add", ".")
    git("commit", "-qm", "Base")
    git("tag", "v2.4.1")
    env = dict(os.environ, GITHUB_ACTIONS="true", GITHUB_REPOSITORY="metacritical/Bender",
               GITHUB_REF="refs/heads/master", GITHUB_EVENT_NAME="push",
               GITHUB_OUTPUT=str(root / "output"))
    cmd = [sys.executable, "-B", str(script), "--stamp"]
    for msg, expected in [
        ("fix: crash", "2.4.2-alpha.1"), ("docs: guide", "2.4.2-beta.3"),
        ("fix: bounds", "2.4.2-rc.5"), ("test: bounds", "2.4.2"),
        ("Support affine loops", "2.5.0-alpha.1"), ("feat(vm): opcode", "2.5.0-alpha.3"),
        ("refactor!: ABI", "3.0.0-alpha.5"),
        ("change\n\nBREAKING CHANGE: remove call", "3.0.0-alpha.7"),
    ]:
        git("commit", "-q", "--allow-empty", "-m", msg)
        env["GITHUB_SHA"] = git("rev-parse", "HEAD")
        if not (root / "output").exists():
            for key, val in [("GITHUB_EVENT_NAME", "pull_request"), ("GITHUB_EVENT_NAME", "workflow_dispatch"),
                             ("GITHUB_REPOSITORY", "fork/Bender"), ("GITHUB_REF", "refs/heads/work"),
                             ("GITHUB_SHA", "stale")]:
                denied = subprocess.run(cmd, cwd=root, env={**env, key: val}, capture_output=True)
                assert denied.returncode and not git("status", "--porcelain")
        subprocess.run(cmd, cwd=root, env=env, check=True)
        assert (root / "output").read_text().splitlines()[-1] == "tag=v" + expected
        assert f'"{expected}"' in (root / "src/conf/benderconf.h").read_text()
        assert f"version : '{expected}'" in (root / "meson.build").read_text()
        readme = (root / "README.md").read_text(encoding="utf8")
        for arch in ["arm64", "x86_64"]:
            assert readme.count(f"/download/v{expected}/bender-v{expected}-macos-{arch}.tar.gz") == 2
        assert "/releases/latest)" in readme
        git("commit", "-qam", "Release Bender v" + expected)
        git("tag", "v" + expected)
        git("update-ref", "refs/remotes/origin/master", "HEAD")
        tagged = dict(env, GITHUB_REF="refs/tags/v" + expected, GITHUB_SHA=git("rev-parse", "HEAD"))
        verify = [*cmd[:-1], "--verify-tag"]
        subprocess.run(verify, cwd=root, env=tagged, check=True)
        assert (root / "output").read_text().splitlines()[-1] == "tag=v" + expected
        for key, value in [("GITHUB_REF", "refs/tags/v1.0"), ("GITHUB_EVENT_NAME", "pull_request"),
                           ("GITHUB_SHA", "stale"), ("GITHUB_REPOSITORY", "fork/Bender")]:
            assert subprocess.run(verify, cwd=root, env={**tagged, key: value}, capture_output=True).returncode
        git("update-ref", "refs/remotes/origin/master", "HEAD^")
        assert subprocess.run(verify, cwd=root, env=tagged, capture_output=True).returncode
    git("branch", "candidate")
    git("bundle", "create", "candidate.bundle", env["GITHUB_SHA"] + "..candidate")
    git("fetch", "-q", "./candidate.bundle", "refs/heads/candidate")
    assert git("rev-parse", "FETCH_HEAD") == git("rev-parse", "HEAD")
    assert subprocess.run(cmd, cwd=root, env={**env, "GITHUB_SHA": git("rev-parse", "HEAD")},
                          capture_output=True).returncode
