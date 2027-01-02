"""Exercise the downloadable charts offline with small dataset fixtures."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
env = dict(os.environ, BENDER_NO_PROFILE="1", BENDER_PATH=str(root / "lib"))
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    for label, n in [("pos", 49), ("neg", 50)]:
        folder = work / "aclImdb/train" / label
        folder.mkdir(parents=True)
        (folder / "1.txt").write_text("\u00a0".join(["word"] * n), encoding="utf8")
    (work / "ml-100k").mkdir()
    (work / "ml-100k/u.data").write_text("1\t1\t1\t0\n1\t2\t5\t0\n")
    for stem, mark, count in [("loss-tangent", "polyline", 2), ("positions", "rect", 1921),
                              ("review-lengths", "rect", 20), ("ratings", "rect", 6)]:
        script = root / "examples/ml" / (stem + ".ben")
        subprocess.run([Path(sys.argv[1]).resolve(), script], cwd=work, env=env,
                       check=True, timeout=30, stdout=subprocess.DEVNULL)
        chart = ET.parse(work / (stem + ".svg"))
        assert len(chart.findall(".//{*}" + mark)) == count
        if stem in ("review-lengths", "ratings"):
            values = [int(t.text) for t in chart.findall(".//{*}rect/{*}title")]
            expected = [1, 1] + [0] * 17 if stem == "review-lengths" else [1, 0, 0, 0, 1]
            assert values == expected, (stem, values)
print("Verified four downloadable Bender charts")
