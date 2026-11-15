#!/usr/bin/env python3
"""Guard: tests must not hardcode shared /tmp/ paths (AI-authored).

Concurrent worktrees running `make test` collide on fixed /tmp paths.
Use a private directory under $TMPDIR (mktemp, or (os/getenv "TMPDIR") plus
(os/getpid) in Bender). The `/tmp` fallback literal without a trailing slash
is fine; a literal `/tmp/` is flagged.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUFFIXES = {".ben", ".sh", ".py", ".c", ".h"}
SKIP_PREFIXES = ("test/results/", "test/fixtures/", "test/manual/")
# path -> reason; intentionally empty. Add only with justification.
ALLOW = {
    "test/test-no-fixed-tmp.py": "this guard mentions the pattern",
}
# A leading word char/$ means a relative or variable-rooted path ($PWD/tmp/).
PATTERN = re.compile(r"(?<![\w$}])/(?:private/|var/)?tmp/")


def tracked():
    out = subprocess.run(["git", "ls-files", "test", "Makefile"], cwd=ROOT,
                         check=True, capture_output=True, text=True).stdout
    return out.split()


def main():
    bad = []
    for rel in tracked():
        if rel.startswith(SKIP_PREFIXES) or rel in ALLOW:
            continue
        p = ROOT / rel
        if rel != "Makefile" and p.suffix not in SUFFIXES:
            continue
        if not p.is_file():
            continue
        for n, line in enumerate(p.read_text(errors="replace").splitlines(), 1):
            if PATTERN.search(line):
                bad.append(f"{rel}:{n}: {line.strip()[:100]}")
    if bad:
        print("hardcoded shared tmp path(s); use a private $TMPDIR-based dir:")
        print("\n".join(bad))
        return 1
    print("test-no-fixed-tmp: ok")
    return 0


sys.exit(main())
