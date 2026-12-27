#!/usr/bin/env python3
"""AI-authored guard: Meson must install the complete Make AOT tool list."""
from pathlib import Path
import re

root = Path(__file__).resolve().parent.parent
make = (root / 'Makefile').read_text()
meson = (root / 'meson.build').read_text()
make = make[make.index('CALLGRAPH_MODULES='):make.index('BENDER_MANPATH?=')]
meson = meson[meson.index('# Complete Make BENDER_INSTALLED_TOOLS'):meson.index('patched_bender =')]
# Only WPO_TOOLS is installed. The optional bootstrap also references
# build-tree-only shell and test sources in its recipes.
wpo = (root / 'tools/wpo/targets.mk').read_text().replace('\\\n', ' ')
make += '\n'.join(line for line in wpo.splitlines() if re.match(r'^WPO_TOOLS\s*\+?=', line))
pattern = r'tools/(?:wpo/[\w.-]+\.(?:ben|c|h)|[\w.-]+\.(?:ben|c))\b'
missing = sorted(set(re.findall(pattern, make)) - set(re.findall(pattern, meson)))
if missing:
    raise SystemExit('Meson missing Make AOT tools: ' + ', '.join(missing))
print('Meson includes the Make AOT tool closure')
