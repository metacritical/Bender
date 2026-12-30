"""AI-authored attribution checks for speculative numeric-prefix guards."""
import re


BASE = "1449bd49717fa70a6c50b4938963cc82ed4b24b9"
MODULE = "tools/native-loop-strip-bounds.ben"
GUARD = re.compile(rb"!bender_checktype\((nxls_e\d+_\[nxls_j_\]), BENDER_NUMBER\)"
                   rb"(?=\) return (nxls_nx_\d+_\d+)_c\()")
READS = re.compile(rb"^numeric-prefix (nxls_nx_\d+_\d+) reads=(\d+)$", re.M)


def compare_prefixes(before, after):
    """The bounds, arrays, fallback calls and all unrelated code must match."""
    expected, count = GUARD.subn(rb"(bender_u64(\1) << 1) > UINT64_C(0xffe0000000000000)", before)
    if (count != before.count(b"/* WPO numeric prefix:") or expected != after
            or count != after.count(b"_[nxls_j_]) << 1) > UINT64_C(0xffe0000000000000)")):
        raise ValueError("unmatched numeric-prefix guard or unrelated code change")
    return count


def prefix_reads(before, log, counters):
    """A positive completed read requires the whole strip's prefix to pass."""
    sites = {tag.decode() for _, tag in GUARD.findall(before)}
    records = READS.findall(log)
    reads = {tag.decode(): int(n) for tag, n in records}
    if not sites <= counters.keys():
        raise ValueError("missing strip activation counters")
    # The prefix reporter omits zero reads. Accept that omission only if
    # the independent activation/guard-refusal/generic counts are all zero.
    inactive = {tag for tag in sites if counters[tag] == [0, 0, 0]}
    if (not reads or set(reads) != sites - inactive or min(reads.values()) <= 0
            or len(reads) != len(records) or len(records) != log.count(b"numeric-prefix ")):
        raise ValueError(f"unverified prefix execution: {sites} {reads}")
    return {tag: reads.get(tag, 0) for tag in sorted(sites)}


def verify_probes(code, sites, diagnostics, activity):
    before, after = code
    if not sites or compare_prefixes(code[before], code[after]) != sites:
        raise ValueError("missing prefix sites")
    counts = {}
    for n, runs in diagnostics.items():
        rows = {arm: prefix_reads(code[before], runs[arm], activity[n][arm]) for arm in code}
        if rows[before] != rows[after]:
            raise ValueError(f"N={n}: prefix read counts diverged: {rows}")
        counts[n] = rows
    return dict(counts=counts)
