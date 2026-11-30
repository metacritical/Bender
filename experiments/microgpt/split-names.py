"""AI-authored reproducible train/validation split for Karpathy's names.txt."""

import argparse
from collections import defaultdict
from pathlib import Path
from random import Random


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    names = sorted({line.strip() for line in args.source.read_text().splitlines() if line.strip()})
    target = 256
    if len(names) <= target:
        raise ValueError("expected more than 256 unique names")
    rng = Random(20240601)
    rng.shuffle(names)
    groups = defaultdict(list)
    for name in names:
        groups[len(name)].append(name)
    counts = {k: divmod(len(v) * target, len(names)) for k, v in groups.items()}
    quotas = {k: q for k, (q, _) in counts.items()}
    for k in sorted(groups, key=lambda k: -counts[k][1])[:target - sum(quotas.values())]:
        quotas[k] += 1
    validation = {name for k, v in groups.items() for name in v[:quotas[k]]}
    train = [name for name in names if name not in validation]
    if set(''.join(validation)) - set(''.join(train)):
        raise ValueError("split leaves a validation byte absent from training")
    held_out = [name for name in names if name in validation]
    rng.shuffle(train)
    rng.shuffle(held_out)
    args.output.mkdir(parents=True, exist_ok=True)
    for file, subset in (("train.txt", train), ("val.txt", held_out)):
        with (args.output / file).open("x", encoding="ascii", newline="\n") as out:
            out.write("\n".join(subset) + "\n")
    print(f"{len(train)} train, {len(held_out)} validation")


if __name__ == "__main__":
    main()
