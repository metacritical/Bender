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
examples = 0
chapters = 0
for page in site.glob("*.html"):
    text = page.read_text(encoding="utf8")
    anchors = re.findall(r' id="([^"]+)"', text)
    ids[page.name] = set(anchors)
    if page.name.startswith("reading-"):
        assert len(anchors) == len(ids[page.name]), page
        counts[0] += 1
        houses = text.count('id="example-1-2-house-') // 2
        counts[1] += text.count('class="lang-python"') - text.count('class="example-tabs"') + text.count('class="plot-output"') + houses
        counts[2] += text.count('class="lang-bender"') - text.count('class="plot-output"') - houses
        figures.update(re.findall(r'src="(figure-[^"]+)"', text))
        assert 'src="http' not in text, page
        if 'class="math ' in text:
            assert '<math ' in text, page
    if page.name.startswith("g-b2l-"):
        chapters += 1
        assert len(anchors) == len(ids[page.name]), page
        assert "Read the section and Python examples" not in text, page
        assert '<main class="prose reading">' in text and '<section' in text, page
        groups = text.split('<div class="example-tabs"')[1:]
        assert groups and len(groups) == text.count('class="lang-bender"'), page
        for group in groups:
            bender, python = group.split('<div class="python-panel">')
            assert bender.count('class="lang-bender"') == 1
            assert 'class="lang-python"' in python.split('</pre>')[0]
            labels = re.findall(r'<label for="([^"]+)">', group)
            assert len(labels) == 2 and all(k in ids[page.name] for k in labels)
            examples += 'class="plot-output"' not in group
    if page.name.startswith(("reading-", "g-b2l")):
        for href in re.findall(r' (?:href|src)="([^"]+)"', text):
            u = urlsplit(href)
            if not u.scheme and not u.netloc:
                links.append((page.name, u.path or page.name, unquote(u.fragment)))
for origin, name, frag in links:
    assert (site / name).is_file(), (origin, name)
    assert not frag or frag in ids[name], (origin, name, frag)
assert counts == [287, 6554, 232], counts
assert (chapters, examples) == (30, 244)
chapter = (site / "g-b2l-01.html").read_text()
assert chapter.count('id="example-1-2-house-') == 24
assert all(x in chapter for x in ["3.285714", "556.421104", "76128.710455", "4 complete out of 10"])
assert len(figures) == 1778
for chapter, stem in [(1, "loss-tangent"), (10, "positions"), (19, "review-lengths"), (30, "ratings")]:
    assert f'src="{stem}.svg"' in (site / f"g-b2l-{chapter:02}.html").read_text(encoding="utf8")
print("Verified 287 readings, 6,554 original Python blocks, 232 pairs, four charts, 1,778 figures and", len(links), "links")
