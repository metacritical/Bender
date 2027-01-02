"""Check the built book, including links shared with the product docs.
AI-authored by OpenAI GPT-6.3 Astra.
"""
from pathlib import Path
import hashlib
import re
import sys
from urllib.parse import unquote, urlsplit
from html.parser import HTMLParser


class Coverage(HTMLParser):
    """Count original Python cells inside and outside language switches."""
    def __init__(self):
        super().__init__()
        self.panels = []
        self.paired = self.remaining = 0

    def handle_starttag(self, tag, attrs):
        kind = dict(attrs).get("class")
        if tag == "div":
            self.panels.append(kind == "python-panel")
        if tag == "code" and kind == "lang-python":
            if any(self.panels):
                self.paired += 1
            else:
                self.remaining += 1

    def handle_endtag(self, tag):
        if tag == "div":
            self.panels.pop()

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
        houses = len(re.findall(r'id="example-(?:Preface|[\d-]+)-(?:house|notebook)-\d+-ben"', text))
        if page.name == "reading-000.html":
            preface = Coverage()
            preface.feed(text)
            assert (preface.paired, preface.remaining, houses) == (5, 0, 2)
        counts[1] += text.count('class="lang-python"') - text.count('class="example-tabs"') + text.count('class="plot-output"') + houses
        counts[2] += text.count('class="lang-bender"') - text.count('class="plot-output"') - houses
        figures.update(re.findall(r'src="(figure-[^"]+)"', text))
        assert 'src="http' not in text, page
        if 'class="math ' in text:
            assert '<math ' in text, page
    if page.name.startswith("g-b2l-"):
        coverage = Coverage()
        coverage.feed(text)
        assert not coverage.panels
        print(f"{page.stem}: {coverage.paired} paired Python blocks, {coverage.remaining} unpaired")
        if int(page.stem[-2:]) <= 13:
            assert coverage.remaining == 0, page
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
assert (chapters, examples) == (30, 1436), (chapters, examples)
systems = (site / "g-b2l-13.html").read_text()
for section, cells in enumerate([15, 2, 8, 15, 17, 18, 14, 24], 1):
    assert systems.count(f'id="example-13-{section}-notebook-') == 2 * cells
recurrences = (site / "g-b2l-12.html").read_text()
for section, cells in enumerate([15, 8, 10, 7, 18, 15, 12, 9], 1):
    assert recurrences.count(f'id="example-12-{section}-notebook-') == 2 * cells
transformers = (site / "g-b2l-11.html").read_text()
for section, cells in enumerate([10, 21, 22, 12, 14, 10, 12], 1):
    assert transformers.count(f'id="example-11-{section}-notebook-') == 2 * cells
attention = (site / "g-b2l-10.html").read_text()
for section, cells in enumerate([4, 16, 9, 14, 8, 11, 15], 1):
    assert attention.count(f'id="example-10-{section}-notebook-') == 2 * cells
optim = (site / "g-b2l-09.html").read_text()
for section, cells in enumerate([11, 10, 15, 9, 15, 10, 9, 14, 12, 14], 1):
    assert optim.count(f'id="example-9-{section}-notebook-') == 2 * cells
airfoil = (site / "airfoil_self_noise.dat").read_text().replace("\n", "\r\n").encode()
assert hashlib.sha1(airfoil).hexdigest() == "76e5be1548fd8222e5074cf0faae75edff8cf93f"
sequences = (site / "g-b2l-08.html").read_text()
for section, cells in enumerate([13, 29, 20, 36, 6, 15], 1):
    assert sequences.count(f'id="example-8-{section}-notebook-') == 2 * cells
assert hashlib.sha1((site / "timemachine.txt").read_bytes()).hexdigest() == "090b5e7e70c295757f55df93cb0a180b9691891a"
modern = (site / "g-b2l-07.html").read_text()
for section, cells in enumerate([7, 17, 10, 18, 13, 11, 9, 16], 1):
    assert modern.count(f'id="example-7-{section}-notebook-') == 2 * cells
vision = (site / "g-b2l-06.html").read_text()
for section, cells in enumerate([11, 5, 7, 11, 11], 2):
    assert vision.count(f'id="example-6-{section}-notebook-') == 2 * cells
modules = (site / "g-b2l-05.html").read_text()
for section, cells in enumerate([23, 17, 7, 17, 18, 16, 21, 14], 1):
    assert modules.count(f'id="example-5-{section}-notebook-') == 2 * cells
perceptrons = (site / "g-b2l-04.html").read_text()
for section, cells in enumerate([1, 14, 2, 6, 11, 7, 16], 1):
    assert perceptrons.count(f'id="example-4-{section}-notebook-') == 2 * cells
classification = (site / "g-b2l-03.html").read_text()
for section, cells in enumerate([12, 25, 6, 3, 8], 2):
    assert classification.count(f'id="example-3-{section}-notebook-') == 2 * cells
assert (site / "fashion.bin").stat().st_size == 2000 * 785
assert "Zalando" in (site / "FASHION-LICENSE").read_text()
prelim = (site / "g-b2l-01.html").read_text()
for section, cells in enumerate([37, 12, 27, 9, 12, 9], 1):
    key = "house" if section == 2 else "notebook"
    assert prelim.count(f'id="example-1-{section}-{key}-') == 2 * cells
regression = (site / "g-b2l-02.html").read_text()
for section, cells in enumerate([6, 6, 13, 29, 7, 11, 13], 1):
    assert regression.count(f'id="example-2-{section}-notebook-') == 2 * cells
    assert (site / f"2.{section}.ben").read_text().count("# %%") == cells - 1
chapter = (site / "g-b2l-01.html").read_text()
assert chapter.count('id="example-1-2-house-') == 24
assert all(x in chapter for x in ["3.285714", "556.421104", "76128.710455", "4 complete out of 10"])
assert len(figures) == 1778
for chapter, stem in [(1, "b2l-1.4-loss-tangent"), (10, "b2l-10.4-positions"), (19, "review-lengths"), (30, "ratings")]:
    assert f'src="{stem}.svg"' in (site / f"g-b2l-{chapter:02}.html").read_text(encoding="utf8")
print("Verified 287 readings, 6,554 original Python blocks, 232 pairs, 1206 notebook cells including preface, 1,778 figures and", len(links), "links")
