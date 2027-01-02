"""Build a passive, offline snapshot of the published D2L chapters.
Only the maintainer's import step needs lxml, PyYAML and KaTeX.
AI-authored by OpenAI GPT-6.3 Astra.
"""
from collections import Counter
from pathlib import Path
from urllib.parse import urljoin, urldefrag, urlsplit, unquote
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import hashlib
import html
import json
import re
import subprocess
import sys
import yaml
from lxml import html as dom, etree

root = Path(sys.argv[1])
out = Path("docs/book")
out.mkdir(exist_ok=True)
source = root / "d2l-source"
base = "https://d2l.ai/"
chapters = yaml.safe_load((source / "_quarto.yml").read_text())["book"]["chapters"]
paths = [p.replace(".qmd", ".html") for g in chapters[1:-1]
         for p in [g["part"], *g["chapters"]]] + ["references.html"]
pages = {base + p: f"reading-{i:03d}.html" for i, p in enumerate(paths)}
stats = Counter()
figures = {}
math = set()


def article(p):
    body = dom.parse(str(root / "book-pages" / p), parser=dom.HTMLParser(encoding="utf-8")).find(".//main")
    assert body is not None
    return body


def filekey(url):
    return hashlib.sha256(url.encode()).hexdigest()[:16] + "." + url.split(".")[-1]


def download(url, dest):
    """Save a missing source asset without replacing an existing snapshot."""
    if dest.is_file():
        return
    if urlsplit(url).scheme != "https" or urlsplit(url).hostname not in {
        "d2l.ai", "user-images.githubusercontent.com"
    }:
        raise ValueError(url)
    dest.parent.mkdir(exist_ok=True, parents=True)
    data = subprocess.check_output(["curl", "-fsSL", "--max-time", "60", "--retry", "2", url])
    dest.write_bytes(data)


if "--fetch" in sys.argv:
    for path in paths:
        download(base + path, root / "book-pages" / path)
        for img in article(path).iter("img"):
            url = urljoin(base + path, img.get("src"))
            dest = root / "book-figures" / filekey(url)
            local = source / urlsplit(url).path.lstrip("/")
            if not dest.exists() and url.startswith(base+"img/") and local.is_file():
                data = local.read_bytes()
                if not data.startswith(b"version https://git-lfs"):
                    dest.parent.mkdir(exist_ok=True)
                    dest.write_bytes(data)
            download(url, dest)


def put(z, key, data):
    z.writestr(ZipInfo(key), data, compress_type=ZIP_DEFLATED, compresslevel=9)


def mathkey(node):
    return ("display" in node.classes, node.text_content().strip()[2:-2].strip())


ids = {}
for path in paths:
    main = article(path)
    math.update(mathkey(n) for n in main.find_class("math"))
    ids[base+path] = {n.get("id") for n in main.iter() if n.get("id")}
compiler = r"""
const katex = require("katex");
const eqs=JSON.parse(require("fs").readFileSync(0,"utf8"));
for(const [displayMode,tex] of eqs) {
  try {
    console.log(JSON.stringify(katex.renderToString(tex, {displayMode,output:"mathml",
      strict:"ignore", trust:false, maxExpand:1000, maxSize:30})));
  } catch {console.log("null")}
}
"""
eqs = sorted(math)
rendered = subprocess.check_output(["node", "-e", compiler], input=json.dumps(eqs).encode())
formula = dict(zip(eqs, map(json.loads, rendered.splitlines()), strict=True))
print("Equations", len(eqs), "TeX fallbacks", sum(not x for x in formula.values()), flush=True)
allowed = set("div span p li code pre em a section strong ul ol figure img h1 h2 h3 h4 h5 h6 tr td th figcaption table thead tbody blockquote sub sup details summary".split())


def convert(path):
    body = article(path)
    url = base + path
    title = " ".join(body.find(".//h1").text_content().split())
    tabs = {a.get("id"): a.text_content() for a in body.xpath('.//a[@role="tab"]')}
    for n in body.xpath('.//button|.//nav|.//ul[@role="tablist"]|.//colgroup|.//comment()'):
        n.getparent().remove(n)
    for n in body.find_class("tab-pane"):
        n.tag = "details"
        header = dom.Element("summary")
        header.text = tabs[n.get("aria-labelledby")]
        n.insert(0, header)
        if "active" in n.classes:
            n.set("open", "open")
    for n in body.iter("pre"):
        python = "python" in n.classes
        text = n.text_content()
        n.clear()
        child = dom.Element("code")
        child.text = text
        child.set("class", "lang-python" if python else "lang-text")
        stats["python"] += python
        n.append(child)
    for n in list(body.iterdescendants()):
        tag = n.tag
        if tag not in allowed:
            n.drop_tag()
            continue
        attrs = dict(n.attrib)
        n.attrib.clear()
        for k in ("id", "colspan", "rowspan", "open", "start"):
            if k in attrs:
                n.set(k, attrs[k])
        if tag == "img":
            src = urljoin(url, attrs["src"])
            assert urlsplit(src).hostname in {"d2l.ai", "user-images.githubusercontent.com"}
            f = "figure-" + filekey(src)
            figures[f] = src
            n.set("src", f)
            n.set("loading", "lazy")
            n.set("alt", attrs.get("alt") or title + " — illustration or notebook output")
        if tag == "a":
            href = urljoin(url, attrs.get("href", ""))
            target, frag = urldefrag(href)
            if target in pages and (not frag or unquote(frag) in ids[target]):
                n.set("href", pages[target] + ("#"+frag if frag else ""))
            elif urlsplit(href).scheme in {"http","https","mailto"}:
                n.set("href", href)
        cls = attrs.get("class", "").split()
        if tag == "code" and cls and cls[0] in {"lang-python","lang-text"}:
            n.set("class",cls[0])
        if "math" in cls:
            n.set("class", attrs["class"])
    for n in body.find_class("math"):
        result = formula[mathkey(n)]
        if result:
            node = etree.fromstring(result.encode()).find(".//{*}math")
            for extra in node.findall(".//{*}annotation"):
                extra.getparent().remove(extra)
            n.text = None
            n[:] = [node]
        else:
            stats["tex"] += 1
    text = "".join(dom.tostring(n, encoding="unicode",method="html") for n in body)
    return title, text


manifest = []
with ZipFile(out / "readings.zip","w") as z:
    for path in paths:
        title, text = convert(path)
        name = pages[base+path]
        manifest.append([name, title, base+path])
        put(z, name, text)
(out / "contents.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=1)+"\n")
print(stats, len(figures),flush=True)
for start in range(0, len(figures), 150):
    with ZipFile(out / f"figures-{start//150:02d}.zip","w") as z:
        for name, url in sorted(figures.items())[start:start+150]:
            data = (root / "book-figures" / filekey(url)).read_bytes()
            if name.endswith(".svg"):
                node = etree.fromstring(data, etree.XMLParser(no_network=True, resolve_entities=False))
                assert node.tag.endswith("svg")
                for e in node.iter():
                    if not isinstance(e.tag,str):
                        continue
                    assert e.tag.split("}")[-1] not in {"foreignObject","script"},url
                    for k,v in list(e.attrib.items()):
                        if k.startswith("on") or (k.endswith("href") and not v.startswith(("#","data:image/"))):
                            del e.attrib[k]
                data = etree.tostring(node)
            else:
                assert data.startswith((b"\x89PNG", b"\xff\xd8")),url
            put(z,name,data)
