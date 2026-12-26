#!/usr/bin/env python3
"""AI-authored guard: Meson must install the complete Make AOT tool list."""
from pathlib import Path
import re

root = Path(__file__).resolve().parent.parent
make = (root / 'Makefile').read_text()
meson = (root / 'meson.build').read_text()
make = make[make.index('CALLGRAPH_MODULES='):make.index('BENDER_MANPATH?=')]
meson = meson[meson.index('# Complete Make BENDER_INSTALLED_TOOLS'):meson.index('patched_bender =')]
make += (root / 'tools/wpo/targets.mk').read_text()
pattern = r'tools/(?:wpo/)?[\w.-]+\.(?:ben|c)'
missing = sorted(set(re.findall(pattern, make)) - set(re.findall(pattern, meson)))
if missing:
    raise SystemExit('Meson missing Make AOT tools: ' + ', '.join(missing))
print('Meson includes the Make AOT tool closure')
