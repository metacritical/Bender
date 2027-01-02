"""Check the built book, including links shared with the product docs.
AI-authored by OpenAI GPT-6.3 Astra.
"""
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit

site = Path(sys.argv[1])
ids = {}
links = []
counts = [0, 0, 0]
figures = set()
for page in site.glob("*.html"):
    text = page.read_text(encoding="utf8")
    anchors = re.findall(r' id="([^"]+)"', text)
    ids[page.name] = set(anchors)
    if page.name.startswith("reading-"):
        assert len(anchors) == len(ids[page.name]), page
        counts[0] += 1
        counts[1] += text.count('class="lang-python"')
        counts[2] += text.count('class="lang-bender"')
        figures.update(re.findall(r'src="(figure-[^"]+)"', text))
        assert 'src="http' not in text, page
        if 'class="math ' in text:
            assert '<math ' in text, page
    if page.name.startswith(("reading-", "g-b2l")):
        for href in re.findall(r' (?:href|src)="([^"]+)"', text):
            u = urlsplit(href)
            if not u.scheme and not u.netloc:
                links.append((page.name, u.path or page.name, unquote(u.fragment)))
for origin, name, frag in links:
    assert (site / name).is_file(), (origin, name)
    assert not frag or frag in ids[name], (origin, name, frag)
assert counts == [287, 6554, 232], counts
assert len(figures) == 1778
print("Verified 287 readings, 6,554 Python blocks, 232 Bender blocks, 1,778 figures and", len(links), "links")
