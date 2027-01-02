"""Build the offline reader from reviewed book archives, without network access.
AI-authored by OpenAI GPT-6.3 Astra.
"""
from pathlib import Path
from zipfile import ZipFile
from html import escape
import json
import re
import sys

assets = Path(__file__).resolve().parents[1] / "docs/book"
site = Path(sys.argv[1])
contents = json.loads((assets / "contents.json").read_text(encoding="utf8"))
links = {url: name for name, title, url in contents}
index = site / "g-b2l.html"
if not index.exists():
    sys.exit(0)
template = index.read_text(encoding="utf8")
head, _, tail = template.partition('<main class="prose">')
assert tail
head = head.replace('href="#', 'href="g-b2l.html#')
footer = "</main>" + tail.split("</main>", 1)[1]
seen = set()
for archive in sorted(assets.glob("figures-*.zip")):
    with ZipFile(archive) as z:
        for name in z.namelist():
            if not re.fullmatch(r"figure-[0-9a-f]{16}\.(svg|png|jpg)", name) or name in seen:
                raise ValueError(name)
            seen.add(name)
            (site / name).write_bytes(z.read(name))


def adjacent(i, label):
    if not 0 <= i < len(contents):
        return ""
    name, title, _ = contents[i]
    return f'<a href="{name}"><small>{label}</small>{escape(title)}</a>'


lessons = {}
by_number = {title.split()[0]: name for name, title, _ in contents if title[0].isdigit()}
for guide in sorted(site.glob("g-b2l*.html")):
    text = guide.read_text(encoding="utf8")
    # Direct bender doc builds keep working links to the public source.
    text = re.sub(r'href="(https://d2l.ai/[^"]+)"',
                  lambda m: f'href="{links[m[1]]}"' if m[1] in links else m[0], text)
    if guide.name in ("g-b2l-01.html", "g-b2l-02.html") and 'class="full-reading"' not in text:
        text = re.sub(r'<h2 id="[^"]+">(\d+\.\d+) .*?</h2>',
                      lambda m: m[0] + f'<p class="full-reading"><a href="{by_number[m[1]]}">'
                      'Read the full section and Python examples</a></p>', text)
    guide.write_text(text, encoding="utf8")
    for match in re.finditer(r'<h2 id="([^"]+)">(\d+\.\d+) ', text):
        anchor, number = match.groups()
        section = text[match.end():].split("<h2", 1)[0].split('<details class="book-extra"', 1)[0]
        code = re.findall(r'<pre><code class="lang-bender">.*?</code></pre>', section, re.S)
        lessons[number] = (guide.name + "#" + anchor, code)

targets = {}
refs = []
with ZipFile(assets / "readings.zip") as z:
    for i, (name, title, url) in enumerate(contents):
        if not re.fullmatch(r"reading-\d{3}\.html", name):
            raise ValueError(name)
        body = z.read(name).decode()
        # Several framework tabs assign the same ID to equivalent exercises.
        targets[name] = set()
        def unique(match):
            if match[1] in targets[name]:
                return ""
            targets[name].add(match[1])
            return match[0]
        body = re.sub(r' id="([^"]+)"', unique, body)
        refs.extend(re.findall(r'href="(reading-[^"]+)"', body))
        for src in re.findall(r'<img [^>]*?src="([^"]+)"', body):
            if src not in seen:
                raise ValueError((name, src))
        number = title.split()[0]
        chapter = number.split(".")[0]
        home = f"g-b2l-{int(chapter):02}.html" if chapter.isdigit() else "g-b2l.html"
        target, code = lessons.get(number, (home, []))
        intro = (f'<p class="eyebrow"><a href="g-b2l.html">ML Book</a> · '
                 f'<a href="{target}">Bender lesson</a> · <a href="{url}">D2L original</a></p>')
        if "." in number and not code and not title.endswith("Further Reading"):
            raise ValueError(f"Missing Bender example for {title}")
        if code:
            intro += ('<details class="book-extra"><summary>Run the Bender example</summary>'
                      + "".join(code) + f'<a href="{target}">Walk through this example</a></details>')
        pager = '<nav class="pager">' + adjacent(i-1,"← Previous") + adjacent(i+1,"Next →") + "</nav>"
        prefix = re.sub(r"<title>.*?</title>", lambda _: "<title>"+escape(title)+" · Bender ML Book</title>", head)
        page = (prefix + '<main class="prose reading">' + intro + body
                + '<p>Adapted from <a href="'+url+'">Dive into Deep Learning</a> · '
                '<a href="g-b2l.html#sources-and-permissions">Authors and licenses</a></p>'
                + pager + footer)
        (site / name).write_text(page, encoding="utf8")
for href in refs:
    path, _, frag = href.partition("#")
    if path not in targets or (frag and frag not in targets[path]):
        raise ValueError(href)
print(f"Book: {len(targets)} readings, {len(seen)} figures, {len(lessons)} lesson links")
