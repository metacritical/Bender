"""AI-authored: advance the in-tree Homebrew formula after publication."""
from pathlib import Path
import re
import sys


def pin(text, tag, revision):
    version = r"v(\d+)\.(\d+)\.(\d+)"
    new = re.fullmatch(version, tag)
    if not new or not re.fullmatch("[0-9a-f]{40}", revision):
        raise ValueError("expected a stable tag and full commit ID")
    pattern = rf'tag:\s+"{version}",\n      revision: "([0-9a-f]{{40}})"'
    old, = re.finditer(pattern, text)
    current = tuple(map(int, old.groups()[:3]))
    target = tuple(map(int, new.groups()))
    if current == target and old[4] != revision:
        raise ValueError("refusing a changed release commit")
    if target <= current:
        return text
    return text[:old.start()] + f'tag:      "{tag}",\n      revision: "{revision}"' + text[old.end():]


if __name__ == "__main__":
    path = Path("Formula/bender.rb")
    path.write_text(pin(path.read_text(), *sys.argv[1:]))
