"""AI-authored: reproduce the balanced Fashion-MNIST sample from Zalando's gzip files."""
import gzip
import hashlib
from pathlib import Path
import sys

source = Path(sys.argv[1])
target = Path(__file__).resolve().parents[1] / "docs/book/fashion.bin"


def load(name, digest):
    raw = (source / (name + ".gz")).read_bytes()
    assert hashlib.md5(raw, usedforsecurity=False).hexdigest() == digest, name
    return gzip.decompress(raw)


rows = bytearray()
for split, images, labels in [
    ("train", "8d4fb7e6c68d591d4c3dfef9ec88bf0d", "25c81989df183df01b3e8a0aad5dffbe"),
    ("t10k", "bef4ecab320f06d8554ea6380940ec79", "bb300cfdad3c16e7a12a480ee83cd310"),
]:
    pixels = load(split + "-images-idx3-ubyte", images)[16:]
    classes = load(split + "-labels-idx1-ubyte", labels)[8:]
    counts = [0] * 10
    for i, label in enumerate(classes):
        if counts[label] < 100:
            rows.append(label)
            rows.extend(pixels[784*i:784*(i+1)])
            counts[label] += 1
    assert counts == [100] * 10
assert len(rows) == 2000 * 785
target.write_bytes(rows)
