"""AI-authored Fannkuch oracle in the Game's factoradic permutation order."""

from __future__ import annotations

from collections.abc import Iterator
from hashlib import sha256
from math import factorial


def _check_size(n: int) -> None:
    if type(n) is not int or not 1 <= n <= 10:
        raise ValueError("Fannkuch reference size must be an integer from 1 to 10")


def _blocks(items: tuple[int, ...], suffix: tuple[int, ...] = ()) -> Iterator[tuple[int, ...]]:
    """Rotate the active block, fix its last item, then visit its inner blocks."""
    if len(items) == 1:
        yield items + suffix
        return
    for digit in range(len(items)):
        rotated = items[digit:] + items[:digit]
        yield from _blocks(rotated[:-1], (rotated[-1],) + suffix)


def _unrank(n: int, ordinal: int) -> tuple[int, ...]:
    items = list(range(n))
    block_size = factorial(n)
    for width in range(n, 1, -1):
        block_size //= width
        digit, ordinal = divmod(ordinal, block_size)
        items[:width] = items[digit:width] + items[:digit]
    return tuple(items)


def _rank(perm: tuple[int, ...]) -> int:
    items = list(range(len(perm)))
    ordinal = 0
    for width in range(len(perm), 1, -1):
        # The observed final item determines the left rotation of this prefix.
        digit = (items.index(perm[width - 1], 0, width) + 1) % width
        ordinal = ordinal * width + digit
        items[:width] = items[digit:width] + items[:digit]
    return ordinal


def _flip_work(perm: tuple[int, ...]) -> tuple[int, int]:
    work = list(perm)
    flips = swaps = 0
    while work[0]:
        width = work[0] + 1
        work[:width] = work[:width][::-1]
        flips += 1
        swaps += width // 2
    return flips, swaps


def _checked_rows(n: int) -> Iterator[tuple[int, tuple[int, ...], int, int]]:
    total = factorial(n)
    for ordinal, perm in enumerate(_blocks(tuple(range(n)))):
        # Check every small ordinal, and every 512th plus the last at larger
        # sizes. Blocks are disjoint by their final element at each level.
        if n <= 7 or ordinal % 512 == 0 or ordinal == total - 1:
            if perm != _unrank(n, ordinal) or ordinal != _rank(perm):
                raise RuntimeError(f"factoradic order disagreement at n={n}, ordinal={ordinal}")
        flips, swaps = _flip_work(perm)
        yield ordinal, perm, flips, swaps


def trace(n: int) -> Iterator[tuple[int, tuple[int, ...], int]]:
    """Yield the zero-based ordinal, original permutation, and its flip count."""
    _check_size(n)
    return ((ordinal, perm, flips) for ordinal, perm, flips, _ in _checked_rows(n))


def witness(n: int) -> tuple[bytes, dict[str, int | str]]:
    """Return exact stdout and logical reversal work, not native event counts."""
    _check_size(n)
    digest = sha256()
    total = flip_sum = pair_swaps = zero_flip = max_flips = checksum = 0
    for ordinal, perm, flips, swaps in _checked_rows(n):
        digest.update(bytes(perm))
        total += 1
        flip_sum += flips
        pair_swaps += swaps
        zero_flip += flips == 0
        max_flips = max(max_flips, flips)
        checksum += -flips if ordinal % 2 else flips
    if total != factorial(n) or zero_flip != factorial(n - 1):
        raise RuntimeError(f"permutation or zero-flip count disagrees at n={n}")
    stdout = f"{checksum}\nPfannkuchen({n}) = {max_flips}\n".encode("ascii")
    return stdout, {
        "permutations": total,
        "flips": flip_sum,
        "pair_swaps": pair_swaps,
        "zero_flip": zero_flip,
        "ordered_permutation_sha256": digest.hexdigest(),
        "max_flips": max_flips,
    }
