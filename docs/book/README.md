# Offline textbook sources

The 2027-01-02 snapshot contains **Dive into Deep Learning**, second
edition by Alexander J. Smola. First edition: Aston Zhang, Zachary C.
Lipton, Mu Li and Alexander J. Smola. Adapted for Bender by Pankaj Doharey.
See [credits and terms](../b2l.md#sources-and-permissions), the
[CC BY-SA 4.0 license](../d2l/LICENSE) and the
[sample code license](../d2l/LICENSE-SAMPLECODE). The repository's
top-level license does not replace these terms.

`contents.json` maps each reading to its source URL. The published English
edition determines the text and example outputs. The [source checkout](https://github.com/smolix/d2l-neu/tree/f22856488ff84247181008a9e532fa8d7b51dcfc)
determines the order and supplies the static illustrations. Drafts outside
the table of contents are excluded. The original code is presented as
reference material; page generation never runs notebook cells.

`readings.zip` contains 287 HTML fragments with the original page chrome,
analytics and scripts removed. Formulae are rendered as MathML, framework
tabs become disclosure controls, and source links are rewritten locally.
`figures-*.zip` contain 1,778 illustrations and plots. Figure filenames use
the first 16 hex digits of SHA-256 of the absolute source URL. Archives are
split to limit individual file sizes. Bender examples live in the reviewable
Markdown chapter files. The adaptation, exercises and conversion tooling
are AI-authored by OpenAI GPT-6.3 Astra at Pankaj Doharey's direction.

## Build and verify

From the repository root, use Python 3.10+ and the regular Bender build:

```sh
make NATIVE_EXECUTORS=1 test-ways
make NATIVE_EXECUTORS=1 docs
python3 -B test/book-site.py build/site
```

These commands require no network access. Open `build/site/g-b2l.html`.
`bender doc` by itself produces the labs with external source links.
`make docs` adds the local reading pages, code blocks, diagrams and navigation.

## Maintainer refresh

Use a separate work directory, here `../book-input`, with `curl`, Git,
Node.js, `katex@0.16.22` on `NODE_PATH`, and Python with PyYAML and lxml.

```sh
git clone --filter=blob:none --sparse https://github.com/smolix/d2l-neu ../book-input/d2l-source
git -C ../book-input/d2l-source checkout f22856488ff84247181008a9e532fa8d7b51dcfc
git -C ../book-input/d2l-source sparse-checkout set img
python3 tools/book-import.py ../book-input --fetch
```

The live site may change. To repeat a conversion from cached `book-pages`
and `book-figures` directories, omit `--fetch`. Review content, licenses,
example alignment and the reported math conversion count before publishing.
The importer assumes the reviewed D2L source format. It is not a general
HTML sanitizer. Rebuild and run the checks above after any refresh.
