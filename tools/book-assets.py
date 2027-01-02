"""Import D2L figures and notebook cells without executing upstream code.

Run with a smolix/d2l-neu checkout at REV. AI-authored by OpenAI GPT-6.3 Astra.
"""
import re
import subprocess
import sys
from pathlib import Path
from xml.etree import ElementTree as ET

REV = "f22856488ff84247181008a9e532fa8d7b51dcfc"
PARTS = {
    "preface": ["index"],
    "preliminaries": ["ndarray", "pandas", "linear-algebra", "calculus", "autograd", "probability"],
    "linear-regression": ["linear-regression", "synthetic-regression-data", "linear-regression-scratch",
                          "oo-design", "linear-regression-concise", "generalization", "weight-decay"],
}
OUT = Path(__file__).resolve().parents[1] / "docs/d2l"


def generate(read):
    for license_name in ("LICENSE", "LICENSE-SAMPLECODE"):
        terms = read(license_name).decode().splitlines()
        (OUT / license_name).write_text("\n".join(line.rstrip() for line in terms).rstrip() + "\n", encoding="utf-8")
    for chapter, (part, names) in enumerate(PARTS.items()):
        for section, name in enumerate(names, 1):
            path = f"chapter_{part}/{name}.md"
            source = read(path).decode()
            lesson = source.split("::: {.slide", 1)[0]
            key = f"{chapter}-{section}"
            (OUT / f"{key}.txt").write_text(source.rstrip() + "\n", encoding="utf-8")
            lines = [f"[Original section](https://github.com/smolix/d2l-neu/blob/{REV}/{path}) · "
                     f"[All Python variants and original text](d2l/{key}.txt)"]
            for caption, image in re.findall(r"^!\[(.*)\]\(\.\./img/([a-z0-9-]+\.svg)\)", source, re.M):
                if any(line.endswith(f"](d2l/{image})") for line in lines):
                    continue
                raw = read("img/" + image)
                for element in ET.fromstring(raw).iter():
                    if element.tag.split("}")[-1] in {"script", "foreignObject"}:
                        raise ValueError(image)
                    for k, v in element.attrib.items():
                        if k.startswith("on") or (k.endswith("href") and not v.startswith("#")):
                            raise ValueError(image)
                (OUT / image).write_bytes(b"\n".join(line.rstrip() for line in raw.splitlines()).rstrip() + b"\n")
                if chapter and f"](d2l/{image})" in (OUT.parent / f"b2l-0{chapter}.md").read_text(encoding="utf-8"):
                    continue
                label = caption.split(". ")[0].strip(".")
                if not label or any(c in label for c in r"$[]\\`") or len(label) > 130:
                    label = re.sub(r"^(mdl-|prelim-|linreg-|ndarray-|front-|mlp-|gen-)+", "", image[:-4])
                    label = label.replace("-", " ").capitalize()
                lines.append(f"![{label}](d2l/{image})")
            cells = re.findall(r"^```\{\.python[^\n]*\}\n(.*?)^```", lesson, re.M | re.S)
            for cell in cells:
                if cell.startswith("%load_ext"):
                    continue
                if cell.startswith("%%tab"):
                    tab, cell = cell.split("\n", 1)
                    if "pytorch" not in tab:
                        continue
                lines.append(f"```python\n{cell.rstrip()}\n```")
            (OUT / f"{key}.md").write_text("\n\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    def read(path):
        return subprocess.check_output(["git", "-C", sys.argv[1], "show", f"{REV}:{path}"])
    generate(read)
