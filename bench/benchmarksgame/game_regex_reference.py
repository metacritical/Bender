"""AI-authored, independent byte oracles for the Game regex-redux workload."""

from itertools import product
import re


COUNTS = (
    b"agggtaaa|tttaccct",
    b"[cgt]gggtaaa|tttaccc[acg]",
    b"a[act]ggtaaa|tttacc[agt]t",
    b"ag[act]gtaaa|tttac[agt]ct",
    b"agg[act]taaa|ttta[agt]cct",
    b"aggg[acg]aaa|ttt[cgt]ccct",
    b"agggt[cgt]aa|tt[acg]accct",
    b"agggta[cgt]a|t[acg]taccct",
    b"agggtaa[cgt]|[acg]ttaccct",
)

_SUBSTITUTIONS = (
    (b"tHa[Nt]", b"<4>"),
    (b"aND|caN|Ha[DS]|WaS", b"<3>"),
    (b"a[NSt]|BY", b"<2>"),
    (b"<[^>]*>", b"|"),
    (rb"\|[^|][^|]*\|", b"-"),
)


def literal_motifs(pattern: bytes) -> set[bytes]:
    """Expand alternations of ASCII letters and positive literal letter classes."""
    motifs = set()
    for arm in pattern.split(b"|"):
        columns = []
        i = 0
        while i < len(arm):
            if arm[i] == ord("["):
                end = arm.find(b"]", i + 1)
                if end < 0:
                    raise ValueError(f"unclosed motif class: {pattern!r}")
                column = arm[i + 1:end]
                i = end + 1
            else:
                column = arm[i:i + 1]
                i += 1
            if not column or not column.isalpha():
                raise ValueError(f"unsupported motif token: {pattern!r}")
            columns.append(column)
        if not columns:
            raise ValueError(f"empty motif alternative: {pattern!r}")
        motifs.update(bytes(word) for word in product(*columns))
    return motifs


def _strip_headers(raw: bytes) -> bytes:
    if not raw.startswith(b">") or not raw.endswith(b"\n"):
        raise ValueError("expected LF-terminated FASTA starting with a header")
    if re.search(rb"[^\t\n\x20-\x7e]", raw):
        raise ValueError("expected ASCII FASTA with LF line endings")
    lines = raw.split(b"\n")
    sequence = [line for line in lines if not line.startswith(b">")]
    if any(b">" in line for line in sequence):
        raise ValueError("FASTA headers must start at column zero")
    bases = b"".join(sequence)
    if bases != re.sub(rb"^>[^\n]*\n|\n", b"", raw, flags=re.MULTILINE):
        raise RuntimeError("header-strip oracles disagree")
    return bases


def _count_motifs(bases):
    by_word = {}
    for idx, pattern in enumerate(COUNTS):
        for word in literal_motifs(pattern):
            if len(word) != 8:
                raise RuntimeError(f"not an eight-base motif: {word!r}")
            by_word.setdefault(word, []).append(idx)
    overlap = [0] * len(COUNTS)
    greedy = [0] * len(COUNTS)
    next_start = [0] * len(COUNTS)
    for start in range(len(bases) - 7):
        for idx in by_word.get(bases[start:start + 8], ()):
            overlap[idx] += 1
            if start >= next_start[idx]:
                greedy[idx] += 1
                next_start[idx] = start + 8
    return overlap, greedy


def _word_substitute(text, pattern, replacement):
    words = literal_motifs(pattern)
    width = len(next(iter(words)))
    if any(len(word) != width for word in words):
        raise RuntimeError(f"inconsistent substitution width: {pattern!r}")
    first_bytes = {word[0] for word in words}
    out = bytearray()
    last = i = count = 0
    while i + width <= len(text):
        if text[i] in first_bytes and text[i:i + width] in words:
            out.extend(text[last:i])
            out.extend(replacement)
            i += width
            last = i
            count += 1
        else:
            i += 1
    out.extend(text[last:])
    return bytes(out), count


def _delimiter_substitute(text, opening, closing, replacement, allow_empty):
    out = bytearray()
    last = count = 0
    i = text.find(opening)
    while i >= 0:
        end = text.find(closing, i + 1)
        if end < 0:
            break
        if not allow_empty and end == i + 1:
            # The second adjacent pipe can still open a later match.
            i = end
            continue
        out.extend(text[last:i])
        out.extend(replacement)
        count += 1
        last = end + 1
        i = text.find(opening, last)
    out.extend(text[last:])
    return bytes(out), count


def reference(raw: bytes) -> tuple[bytes, bytes, tuple[int, ...], tuple[int, ...]]:
    """Return stock overlap output, greedy output, then five lengths and counts."""
    bases = _strip_headers(raw)
    overlap, greedy = _count_motifs(bases)
    for i, pattern in enumerate(COUNTS):
        if overlap[i] != sum(1 for _ in re.finditer(b"(?=(?:" + pattern + b"))", bases)):
            raise RuntimeError(f"overlap count oracles disagree: {pattern!r}")
        if greedy[i] != sum(1 for _ in re.finditer(pattern, bases)):
            raise RuntimeError(f"greedy count oracles disagree: {pattern!r}")

    text = bases
    lengths, replacements = [], []
    for i, (pattern, replacement) in enumerate(_SUBSTITUTIONS):
        found = re.subn(pattern, replacement, text)
        if i < 3:
            other = _word_substitute(text, pattern, replacement)
        elif i == 3:
            other = _delimiter_substitute(text, b"<", b">", replacement, True)
        else:
            other = _delimiter_substitute(text, b"|", b"|", replacement, False)
        if found != other:
            raise RuntimeError(f"substitution oracles disagree: {pattern!r}")
        text, count = found
        lengths.append(len(text))
        replacements.append(count)

    tail = f"\n{len(raw)}\n{len(bases)}\n{len(text)}\n".encode("ascii")

    def output(counts):
        return b"".join(p + f" {n}\n".encode("ascii") for p, n in zip(COUNTS, counts)) + tail

    return output(overlap), output(greedy), tuple(lengths), tuple(replacements)
