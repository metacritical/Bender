"""Exercise the paired book lessons. AI-authored by OpenAI GPT-6.3 Astra."""
from pathlib import Path
import os
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
env = dict(os.environ, BENDER_NO_PROFILE="1", BENDER_PATH=str(root / "lib"))
total = 0
for chapter, count in [(1, 6), (2, 7)]:
    text = (root / f"docs/b2l-0{chapter}.md").read_text(encoding="utf-8")
    sections = text.split("\n## ")[1:]
    assert len(sections) == count
    for number, section in enumerate(sections, 1):
        assert section.startswith(f"{chapter}.{number} ")
        blocks = re.findall(r"```(python|bender)\n(.*?)```", section, re.S)
        assert blocks and [lang for lang, _ in blocks] == ["python", "bender"] * (len(blocks) // 2)
        for lang, code in blocks:
            if lang == "python":
                compiled = compile(code, section.splitlines()[0], "exec")
                if "--python" in sys.argv:
                    exec(compiled, {})
            else:
                subprocess.run([sys.argv[1], "-e", code], env=env, cwd=root, check=True, timeout=45)
                total += 1
print("Verified", total, "Bender examples; Python", "executed" if "--python" in sys.argv else "syntax checked")
