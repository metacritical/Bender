"""Build the offline reader from reviewed book archives, without network access.
AI-authored by OpenAI GPT-6.3 Astra.
"""
from pathlib import Path
from zipfile import ZipFile
from html import escape
import json
import re
import sys
import os
import subprocess
import tempfile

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


pair = re.compile(r'(<pre><code class="lang-python">.*?</code></pre>)\s*'
                  r'(<pre><code class="lang-bender">.*?</code></pre>)', re.S)


def language_tabs(number, bender, python):
    """Keep each example independently switchable, including without JS."""
    key = "example-" + number.replace(".", "-")
    return (f'<div class="example-tabs" role="group" aria-label="Example {number}, language">'
            f'<input type="radio" name="{key}" id="{key}-ben" checked>'
            f'<label for="{key}-ben">Bender</label>'
            f'<input type="radio" name="{key}" id="{key}-py">'
            f'<label for="{key}-py">Python</label>'
            f'<div class="bender-panel">{bender}</div>'
            f'<div class="python-panel">{python}</div></div>')


def notebook(body, number, filename):
    source = (assets / filename).read_text()
    requires_fashion = '"fashion.bin"' in source
    requires_wells = '"timemachine.txt"' in source
    requires_airfoil = '"airfoil_self_noise.dat"' in source
    cells = source.strip().split("\n# %%\n")
    root = assets.parents[1]
    with tempfile.TemporaryDirectory() as directory:
        script = Path(directory) / filename
        if requires_airfoil:
            data = (assets / "airfoil_self_noise.dat").read_bytes()
            (site / "airfoil_self_noise.dat").write_bytes(data)
            (Path(directory) / "airfoil_self_noise.dat").write_bytes(data)
        if requires_wells:
            corpus = (assets / "timemachine.txt").read_bytes()
            (site / "timemachine.txt").write_bytes(corpus)
            (Path(directory) / "timemachine.txt").write_bytes(corpus)
        if requires_fashion:
            for item in ["fashion.bin", "FASHION-LICENSE"]:
                (site / item).write_bytes((assets / item).read_bytes())
            (Path(directory) / "fashion.bin").write_bytes((assets / "fashion.bin").read_bytes())
        script.write_text('\n(print "---cell---")\n'.join(cells))
        output = subprocess.check_output(
            [root / "build/bender", script], cwd=directory, text=True,
            timeout=180,
            env=dict(os.environ, BENDER_PATH=str(root / "lib"), BENDER_NO_PROFILE="1"))
        figures = {}
        for path in Path(directory).glob("*.svg"):
            dest = f"b2l-{number}-{path.name}"
            (site / dest).write_bytes(path.read_bytes())
            figures[path.name] = dest
    results = output.split("---cell---\n")
    group = r'(?:<details [^>]*>.*?</details>\s*)+'
    # Some shared Python cells have a separate tabset for their results.
    result = (r'(?:\s*<div></div><div>\s*<div>\s*'
              r'(?:<details [^>]*>\s*<summary>[^<]+</summary>'
              r'(?:<div>\s*(?:<pre><code class="lang-text">[^<]*</code></pre>|'
              r'<div>\s*<figure>(?:(?!</figure>).)*</figure>\s*</div>\s*)'
              r'</div>\s*)+</details>\s*)+</div>\s*</div>)?')
    single = (r'<div id="[^"]+">\s*<div><div id="cb\d+"><pre><code class="lang-python">'
              r'[^<]*</code></pre></div></div>\s*</div>(?:\s*<div>\s*<pre><code class="lang-text">[^<]*</code></pre></div>)?' + result)
    matches = [m for m in re.finditer(group + "|" + single, body, re.S) if 'class="lang-python"' in m[0]]
    if (len(matches) != len(cells) or len(results) != len(cells) or
            sum(m[0].count('class="lang-python"') for m in matches) != body.count('class="lang-python"')):
        raise ValueError(f"Notebook cells changed in {number}")
    key = 'house' if number == '1.2' else 'notebook'
    for i, match in reversed(list(enumerate(matches))):
        panel = f'<pre><code class="lang-bender">{escape(cells[i])}</code></pre>'
        if results[i].strip():
            panel += f'<pre class="{key}-output">{escape(results[i].rstrip())}</pre>'
        for name, dest in sorted(figures.copy().items()):
            if f'"{name}"' in cells[i] or f'"{name.split("-")[0]}-"' in cells[i]:
                panel += f'<img src="{dest}" alt="{escape(name[:-4])}">'
                del figures[name]
        if i == 0 and number == '1.2':
            panel += ('<p><a href="houses.ben">Download all twelve cells</a>. Run once in a fresh directory. '
                      'Columns are immutable vectors. Missing values are <code>nil</code>, so even a column '
                      'with gaps can contain whole numbers. The Python text below describes pandas types. '
                      'Statistics use CPU kernels. For GPU tensor storage choose <code>:metal</code> or '
                      '<code>:mps</code> on supported systems. <code>:auto</code> keeps these tensors on CPU.</p>')
        elif i == 0:
            panel += (f'<p><a href="{filename}">Download Section {number} as a Bender program</a>. '
                      'Run the cells in order in a fresh directory. Outputs below come from the Bender build. '
                      'Random streams and timings can differ from the Python examples.</p>')
            if requires_fashion:
                panel += ('<p>Save <a download href="fashion.bin">fashion.bin</a> beside the program. '
                          'The file contains 100 training and 100 validation images per class. '
                          'Its scores apply only to this sample. '
                          '<a href="https://github.com/zalandoresearch/fashion-mnist">Fashion-MNIST</a> '
                          '© 2017 Zalando SE · <a href="FASHION-LICENSE">MIT license</a>.</p>')
            if number.startswith("7."):
                n = re.search(r'fashion-small "fashion.bin" (\d+)', source)[1]
                panel += (f'<p>This CPU experiment averages 4×4 blocks to make 7×7 images. It uses '
                          f'{n} training images and {n} validation images total. These short runs '
                          'illustrate how the blocks work. Use the full training protocol in the '
                          'Python panel for architecture comparisons.</p>')
            if requires_wells:
                panel += ('<p>Save <a download href="timemachine.txt">The Time Machine</a> by H. G. Wells '
                          'in your working directory. These CPU experiments use the public-domain text '
                          'distributed by <a href="https://d2l-data.s3-accelerate.amazonaws.com/timemachine.txt">'
                          'D2L</a>. Training windows and vocabulary sizes are specified below.</p>')
            if requires_airfoil:
                panel += ('<p>Download <a download href="airfoil_self_noise.dat">airfoil_self_noise.dat</a>. '
                          'Brooks, T., Pope, D., &amp; Marcolini, M. (1989). '
                          '<a href="https://doi.org/10.24432/C5VW2C">Airfoil Self-Noise</a>. '
                          'UCI Machine Learning Repository. '
                          '<a href="https://creativecommons.org/licenses/by/4.0/">CC BY 4.0</a>. '
                          'Line endings converted to LF.</p>')
            if number == "4.7":
                panel += ('<p>The offline output uses generated demonstration rows. To run on the '
                          'competition data, place both D2L files in your working directory: '
                          '<a href="https://d2l-data.s3-accelerate.amazonaws.com/kaggle_house_pred_train.csv">'
                          'kaggle_house_pred_train.csv</a> and '
                          '<a href="https://d2l-data.s3-accelerate.amazonaws.com/kaggle_house_pred_test.csv">'
                          'kaggle_house_pred_test.csv</a>. The program writes submission.csv locally.</p>')
        tabs = language_tabs(f"{number}-{key}-{i}", panel, match[0])
        body = body[:match.start()] + tabs + body[match.end():]
    if figures:
        raise ValueError(f"Unplaced plots: {figures}")
    (site / filename).write_text(source)
    return body


def example_tabs(section, number):
    count = 0

    def tabs(match):
        nonlocal count
        count += 1
        return language_tabs(f"{number}-{count}", match[2], match[1])

    return pair.sub(tabs, section)


plots = {
    "1.4": ("loss-tangent", "w = np.linspace(0, 2, 101)", "Loss and tangent at w = 1", ""),
    "10.4": ("positions", "d2l.show_heatmaps(P[None, None]", "Sinusoidal position codes", ""),
    "19.1": ("review-lengths", "d2l.plt.hist([len(line) for line in train_tokens]",
             "Token counts for 25,000 IMDb training reviews",
             'Extract the <a href="https://ai.stanford.edu/~amaas/data/sentiment/">IMDb dataset</a> '
             'beside the script. The final bin includes 950 tokens. Longer reviews fall outside the plot.'),
    "30.2": ("ratings", "d2l.plt.hist(data[", "Distribution of 100,000 MovieLens ratings",
             'Extract <a href="https://grouplens.org/datasets/movielens/100k/">MovieLens 100K</a> '
             'beside the script.'),
}


def plot_tabs(body, number):
    stem, marker, caption, setup = plots[number]
    script = (assets.parents[1] / "examples/ml" / (stem + ".ben")).read_text(encoding="utf8")
    (site / (stem + ".ben")).write_text(script, encoding="utf8")
    (site / (stem + ".svg")).write_bytes((assets / (stem + ".svg")).read_bytes())
    output = (f'<div class="plot-output"><p>{setup} <a href="{stem}.ben" download>Download {stem}.ben</a></p>'
              f'<img loading="lazy" src="{stem}.svg" alt="{escape(caption)}"></div>')
    bender = '<pre><code class="lang-bender">' + escape(script) + '</code></pre>' + output
    if number in ("10.4", "30.2"):
        # In these sections each framework contains both source and result.
        # Keep the framework controls inside the Python panel.
        group = re.compile(r'(?:<details [^>]*>(?:(?!</details>).)*</details>\s*)+', re.S)
        matches = [m for m in group.finditer(body) if marker in m[0]]
        if len(matches) != 1:
            raise ValueError(f"Unexpected framework group: {number}")
        match = matches[0]
        tabs = language_tabs(f"{number}-plot", bender, match[0])
        return body[:match.start()] + tabs + body[match.end():]

    # Quarto emits either one figure inside a framework pane or a group
    # of framework figures following a shared Python cell.
    figure = r'<div>\s*<div>\s*<figure>[^<]*<p><img [^>]+></p>\s*</figure>\s*</div>\s*</div>'
    group = (r'<div></div><div>\s*<div>\s*(?:<details [^>]+>\s*<summary>[^<]+</summary>'
             + figure + r'\s*</details>\s*)+</div>\s*</div>')
    pattern = (r'(<pre><code class="lang-python">(?:(?!</code>).)*</code></pre>)'
               r'((?:</div>\s*){2,3})(' + group + '|' + figure + ')')
    matches = [m for m in re.finditer(pattern, body, re.S) if marker in m[1]]
    if len(matches) != 1:
        raise ValueError(f"Missing original plot: {number}")
    match = matches[0]
    tabs = language_tabs(f"{number}-plot", bender, match[1] + match[3])
    return body[:match.start()] + tabs + match[2] + body[match.end():]


lessons = {}
chapters = {}
destinations = {}
numbers = {title.split()[0]: name for name, title, _ in contents if title[0].isdigit()}
for guide in sorted(site.glob("g-b2l*.html")):
    text = guide.read_text(encoding="utf8")
    # Direct bender doc builds keep working links to the public source.
    text = re.sub(r'href="(https://d2l.ai/[^"]+)"',
                  lambda m: f'href="{links[m[1]]}"' if m[1] in links else m[0], text)
    if guide == index:
        guide.write_text(text, encoding="utf8")
        continue
    chapter = str(int(guide.stem[-2:]))
    prefix, main = text.split('<main class="prose">', 1)
    main, pager = main.split('<nav class="pager"', 1)
    chapters[chapter] = (prefix, '<nav class="pager"' + pager)
    destinations[numbers[chapter]] = guide.name
    for match in re.finditer(r'<h2 id="([^"]+)">(\d+\.\d+) .*?</h2>', main):
        anchor, number = match.groups()
        section = main[match.end():].split("<h2", 1)[0].split('<details class="book-extra"', 1)[0]
        section = re.sub(r'<p><a href="reading-\d+.html">[^<]+</a></p>', '', section)
        lessons[number] = (anchor, example_tabs(section.strip(), number))
        destinations[numbers[number]] = guide.name + "#" + anchor


def chapter_links(text):
    def rewrite(m):
        page, fragment = m.groups()
        if page not in destinations:
            return m[0]
        dest = destinations[page]
        if fragment:
            dest = dest.split("#")[0] + "#" + page[:-5] + "-" + fragment
        return f'href="{dest}"'
    return re.sub(r'href="(reading-\d+.html)(?:#([^"]+))?"', rewrite, text)


def integrated(body, number):
    """Give each original notebook a private anchor prefix within its chapter."""
    name = numbers[number]
    body = re.sub(r' id="(?!example-)([^"]+)"', rf' id="{name[:-5]}-\1"', body)
    if "." in number:
        anchor = lessons[number][0]
        body = re.sub(r'<(/?)h([1-5])>', lambda m: f'<{m[1]}h{int(m[2])+1}>', body)
        body = body.replace('<h2>', f'<h2 id="{anchor}">', 1)
    return chapter_links(body)

targets = {}
refs = []
parts = {}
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
        if number == "Preface":
            body = notebook(body, "Preface", "preface.ben")
        intro = (f'<p class="eyebrow"><a href="g-b2l.html">ML Book</a> · '
                 f'<a href="{url}">D2L original</a></p>')
        if number in lessons and not title.endswith("Further Reading"):
            example = lessons[number][1]
            if 'class="example-tabs"' not in example:
                raise ValueError(f"Missing example pair for {title}")
            # Start with the author's explanation, then try the small experiment
            # before diving into the first subsection or full notebook.
            start = body.index('</h1>') + 5
            boundary = re.search(r'<section|<div id="[^"]+">|<details|<pre>', body[start:])
            end = start + boundary.start() if boundary else len(body)
            pos = end if boundary else start
            if number == "1.2" or (assets / f"{number}.ben").is_file():
                body = notebook(body, number, "houses.ben" if number == "1.2" else f"{number}.ben")
            body = body[:pos] + '<div class="experiment"><strong>Try it</strong>' + example + '</div>' + body[pos:]
        if number in plots and not (assets / f"{number}.ben").is_file():
            body = plot_tabs(body, number)
        if number in numbers:
            parts[number] = integrated(body, number)
        pager = '<nav class="pager">' + adjacent(i-1,"← Previous") + adjacent(i+1,"Next →") + "</nav>"
        prefix = re.sub(r"<title>.*?</title>", lambda _: "<title>"+escape(title)+" · Bender ML Book</title>", head)
        page = (prefix + '<main class="prose reading">' + intro + body
                + '<p>Adapted from <a href="'+url+'">Dive into Deep Learning</a> · '
                '<a href="g-b2l.html#sources-and-permissions">Authors and licenses</a></p>'
                + pager + footer)
        (site / name).write_text(chapter_links(page), encoding="utf8")
for chapter, (prefix, pager) in chapters.items():
    body = "".join(part for key, part in parts.items() if key.split(".")[0] == chapter)
    page = (prefix + '<main class="prose reading"><p class="eyebrow">ML Book</p>' + body
            + '<p><a href="g-b2l.html#sources-and-permissions">Authors and licenses</a></p>' + pager)
    (site / f"g-b2l-{int(chapter):02}.html").write_text(page, encoding="utf8")
for href in refs:
    path, _, frag = href.partition("#")
    if path not in targets or (frag and frag not in targets[path]):
        raise ValueError(href)
print(f"Book: {len(targets)} readings, {len(seen)} figures, {len(lessons)} lesson links")
