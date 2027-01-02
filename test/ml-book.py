"""Exercise the paired book lessons. AI-authored by OpenAI GPT-6.3 Astra."""
from pathlib import Path
import os
import json
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
env = dict(os.environ, BENDER_NO_PROFILE="1", BENDER_PATH=str(root / "lib"))
total = 0
contents = json.loads((root / "docs/book/contents.json").read_text(encoding="utf8"))
for chapter in range(1, 31):
    text = (root / f"docs/b2l-{chapter:02d}.md").read_text(encoding="utf-8")
    sections = text.split("\n## ")[1:]
    titles = [title for _, title, _ in contents if title.startswith(f"{chapter}.")]
    assert len(sections) == len(titles) > 0
    for number, section in enumerate(sections, 1):
        assert section.splitlines()[0] == titles[number-1], section.splitlines()[0]
        blocks = re.findall(r"```(python|bender)\n(.*?)```", section, re.S)
        if titles[number-1].endswith("Further Reading"):
            continue
        if chapter <= 2:
            assert blocks and [lang for lang, _ in blocks] == ["python", "bender"] * (len(blocks) // 2)
        else:
            assert blocks and any(lang == "bender" for lang, _ in blocks)
        for lang, code in blocks:
            if lang == "python":
                compiled = compile(code, section.splitlines()[0], "exec")
                if "--python" in sys.argv:
                    exec(compiled, {})
            else:
                subprocess.run([sys.argv[1], "-e", code], env=env, cwd=root, check=True, timeout=45,
                               stdout=subprocess.DEVNULL)
                total += 1
assert total == 232
print("Verified", total, "Bender examples; paired Python", "executed" if "--python" in sys.argv else "syntax checked")
