"""Run the tutorial directly from its fenced files, including the production CLI.
AI-authored by OpenAI GPT-6.3 Astra.
"""
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile


root = Path(__file__).resolve().parents[1]
cli = Path(sys.argv[1]).resolve()
source = (root / "docs/ways-of-the-bender.md").read_text(encoding="utf-8")
expected = {"average": "16\nwarm", "data": "roof: 4", "threshold": "2\n16",
            "pipeline": "6", "snapshots": "2", "count": "2", "check": "checks passed",
            "property": "49", "producer": "4", "channel": "16"}
with tempfile.TemporaryDirectory(prefix="bender-ways-") as tmp:
    work = Path(tmp)
    env = dict(os.environ, BENDER_NO_PROFILE="1", BENDER_PATH=str(root / "lib"),
               BENDER_TOOLS=str(root / "tools"), XDG_CACHE_HOME=str(work / "cache"))
    files = re.findall(r"^```bender\n(# file: ([a-z]+)\.ben\n.*?)^```$", source, re.M | re.S)
    assert len(files) == source.count("```bender") == len(expected) + 2
    assert {name for _, name in files} == set(expected) | {"readings", "report"}
    for code, name in files:
        (work / (name + ".ben")).write_text(code, encoding="utf-8")

    def run(*argv, status=0, output=None, error=None):
        p = subprocess.run(argv, cwd=work, env=env, text=True, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=120)
        assert p.returncode == status, p
        if output is not None:
            assert p.stdout == output, p
        if error is not None:
            assert error in p.stderr.splitlines(), p

    for name, output in expected.items():
        run(cli, name + ".ben", output=output + "\n")
    (work / "day.txt").write_bytes(b"18\n21\n0\n25\n")
    (work / "broken.txt").write_bytes(b"18\noffline\n")
    (work / "empty.txt").write_bytes(b" \r\n")
    run(cli, "build", "report.ben", "--production", "--backend", "c", "--no-jit", "-o", "report")
    for command in [(cli, "--no-jit", "report.ben"), (work / "report",)]:
        run(*command, "day.txt", output="count=4 mean=16 warm=2\n")
        run(*command, "broken.txt", status=1, output="", error="bad reading at line 2: offline")
        run(*command, "empty.txt", status=1, output="", error="no readings")
        run(*command, status=1, output="", error="usage: report FILE")
    print("PASS Ways of the Bender: 12 tutorial files, source and compiled report")
