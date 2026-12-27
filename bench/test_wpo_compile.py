"""AI-authored build report regression for POSIX native hosts."""
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from wpo_compile import measure
import unittest

def check_build(tmp):
    source = Path(tmp) / "tiny.ben"
    source.write_text("(defn square [x] (* x x)) (print (square 12))\n")
    out = Path(tmp) / "result"
    report = measure(Path("build/bender"), source, out)
    assert report["exit"] == 0 and report["wall_seconds"] > 0
    assert report["user_seconds"] > 0 and report["peak_rss_bytes"] > 0
    rows = [line.split("\t") for line in (out / "stages.tsv").read_text().splitlines()]
    assert {"callgraph.ben", "mkimage.ben", "cc-link"} <= {row[0] for row in rows}, rows
    assert all(float(elapsed) >= 0 and int(work) >= 0 for _, elapsed, work in rows)
    assert subprocess.check_output([out / "app"]) == b"144\n"


class CompileReport(unittest.TestCase):
    def test_report(self):
        with TemporaryDirectory(dir="build") as tmp:
            check_build(tmp)


if __name__ == "__main__":
    unittest.main()
