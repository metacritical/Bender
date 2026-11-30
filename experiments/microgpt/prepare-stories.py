"""AI-authored bounded download of the official Hugging Face TinyStories splits."""

import argparse
import hashlib
import json
from pathlib import Path
import time
import unicodedata
from urllib.parse import urlencode
from urllib.request import urlopen

ENDPOINT = "https://datasets-server.huggingface.co/rows"
ORIGINAL = "roneneldan/TinyStories"
CLEAN = "karpathy/tinystories-gpt4-clean"
PUNCT = str.maketrans({"‘": "'", "’": "'", "“": '"', "”": '"', "—": "-", "–": "-", "…": "..."})


def normalize(text):
    ascii_text = unicodedata.normalize("NFKD", text.translate(PUNCT)).encode("ascii", "ignore").decode()
    return " ".join(ascii_text.split())


def page(dataset, split, offset, length):
    query = urlencode(dict(dataset=dataset, config="default", split=split,
                           offset=offset, length=length))
    for attempt in range(4):
        try:
            with urlopen(f"{ENDPOINT}?{query}", timeout=30) as response:
                return json.load(response)["rows"]
        except (OSError, ValueError, KeyError):
            if attempt == 3:
                raise
            time.sleep(2**attempt)


def fetch(dataset, split, start, count):
    stories = []
    stop = start + count
    for offset in range(start, stop, 100):
        length = min(100, stop - offset)
        rows = page(dataset, split, offset, length)
        if [row["row_idx"] for row in rows] != list(range(offset, offset + length)):
            raise ValueError(f"unexpected {split} row indices for offset {offset}")
        for row in rows:
            text = normalize(row["row"]["text"])
            if not text or row["truncated_cells"]:
                raise ValueError(f"empty or truncated story: {split}/{row['row_idx']}")
            stories.append(text)
    return stories


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--corpus", choices=("original", "gpt4-clean"), default="original")
    parser.add_argument("--train", type=int, default=1024)
    parser.add_argument("--validation", type=int, default=128)
    args = parser.parse_args()
    if min(args.train, args.validation) < 1:
        parser.error("counts must be positive")
    if args.corpus == "gpt4-clean":
        # Dataset card reserves [0, 10000) for test and [10000, 20000) for validation.
        if args.validation > 10000:
            parser.error("GPT-4 Clean validation is limited to 10,000 rows")
        dataset = CLEAN
        specs = (("train", "train", 20000, args.train),
                 ("validation", "train", 10000, args.validation))
    else:
        dataset = ORIGINAL
        specs = (("train", "train", 0, args.train), ("validation", "validation", 0, args.validation))

    args.output.mkdir(parents=True, exist_ok=True)
    for name, split, start, count in specs:
        target = args.output / f"{name}.txt"
        stories = fetch(dataset, split, start, count)
        data = ("\n".join(stories) + "\n").encode("ascii")
        with target.open("xb") as file:
            file.write(data)
        print(f"{target}: {dataset}/{split}[{start}:{start + count}], {len(data)} bytes, "
              f"SHA256 {hashlib.sha256(data).hexdigest()}", flush=True)


if __name__ == "__main__":
    main()
