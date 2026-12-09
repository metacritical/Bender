"""AI-authored independent full-histogram oracles for Game k-nucleotide."""

from collections import Counter
from itertools import product
import random
import re


MOTIFS = (b"GGT", b"GGTA", b"GGTATT", b"GGTATTTTAATT", b"GGTATTTTAATTTATAGT")
WIDTHS = (1, 2, *(len(motif) for motif in MOTIFS))

_ALPHABET = b"ACGT"
_CODES = dict(zip(_ALPHABET, range(4)))
# Decode a packed byte into four bases, most significant pair first.
_QUADS = tuple(bytes(word) for word in product(_ALPHABET, repeat=4))
_HEADER = re.compile(rb">[!-~][\t -~]*")
_SEQUENCE = re.compile(rb"[A-Za-z]*")
_SELECTED = re.compile(rb"[ACGTacgt]*")


def fixture() -> tuple[bytes, bytes]:
    """Return the R86 four-record fixture and its unwrapped uppercase THREE."""
    longest = MOTIFS[-1]
    seq = bytearray(longest + longest + MOTIFS[-2] + b"GGTGGTA" + b"ACGT" * 7)
    counts = Counter(seq)
    target = max(counts.values()) + 3
    for base in _ALPHABET:
        seq.extend(bytes([base]) * (target - counts[base]))

    rng = random.Random(1729)
    lines = []
    start = 0
    while start < len(seq):
        width = rng.randrange(1, 8)
        lines.append(bytes(base + 32 if rng.randrange(2) else base
                           for base in seq[start:start + width]))
        start += width
    raw = (b">ONE decoy\nggtattttaatttatagt\n>TWO decoy\nACGT\n>THREE selected\n"
           + b"\n".join(lines) + b"\n>FOUR decoy\nGGTA\n")
    return raw, bytes(seq)


def _select_three(raw: bytes) -> bytes:
    if not raw.startswith(b">") or not raw.endswith(b"\n"):
        raise ValueError("expected LF-terminated FASTA starting with a header")
    selected = bytearray()
    seen = 0
    active = False
    start = 0
    while start < len(raw):
        end = raw.index(b"\n", start)
        if raw[start] == ord(">"):
            if not _HEADER.fullmatch(raw, start, end):
                raise ValueError("invalid ASCII FASTA header")
            active = raw.startswith(b">THREE", start, end)
            seen += active
            if seen > 1:
                raise ValueError("expected exactly one >THREE record")
        elif active:
            if not _SELECTED.fullmatch(raw, start, end):
                raise ValueError("THREE sequence must contain only ASCII A/C/G/T bases")
            selected.extend(raw[start:end].upper())
        elif not _SEQUENCE.fullmatch(raw, start, end):
            raise ValueError("invalid ASCII FASTA sequence line")
        start = end + 1
    if seen != 1:
        raise ValueError("expected exactly one >THREE record")
    return bytes(selected)


def _rolling(seq: bytes, width: int) -> Counter[int]:
    mask = (1 << (2 * width)) - 1
    packed = 0
    counts = Counter()
    for end, base in enumerate(seq, 1):
        packed = ((packed << 2) | _CODES[base]) & mask
        if end >= width:
            counts[packed] += 1
    return counts


def _histogram(seq: bytes, width: int) -> Counter[bytes]:
    windows = max(0, len(seq) - width + 1)
    sliced = Counter(seq[start:start + width] for start in range(windows))
    packed = _rolling(seq, width)
    if len(sliced) != len(packed) or sum(sliced.values()) != windows:
        raise RuntimeError(f"k-mer histogram totals disagree at width {width}")
    # Compare one decoded key at a time. Never build a second full bytes table,
    # and release the packed table before constructing the next width.
    groups = (width + 3) // 4
    for bits, count in packed.items():
        word = b"".join(_QUADS[byte] for byte in bits.to_bytes(groups, "big"))[-width:]
        if sliced.get(word) != count:
            raise RuntimeError(f"k-mer histograms disagree at width {width}, key {word!r}")
    return sliced


def reference(raw: bytes) -> tuple[bytes, dict[int, Counter[bytes]]]:
    """Return exact stdout and every overlapping k-mer histogram from THREE."""
    seq = _select_three(raw)
    histograms = {width: _histogram(seq, width) for width in WIDTHS}
    lines = []
    for width in (1, 2):
        table = histograms[width]
        windows = len(seq) - width + 1
        for word, count in sorted(table.items(), key=lambda item: (-item[1], item[0])):
            lines.append(word + f" {100.0 * (count / windows):.3f}".encode("ascii"))
        lines.append(b"")
    for motif in MOTIFS:
        lines.append(str(histograms[len(motif)][motif]).encode("ascii") + b"\t" + motif)
    return b"\n".join(lines) + b"\n", histograms
