#!/usr/bin/env python3
"""Statically check Meson's bootstrap source and image dependency wiring."""

import pathlib
import re

root = pathlib.Path(__file__).resolve().parent.parent
make = (root / 'Makefile').read_text()
meson = (root / 'meson.build').read_text()
boot = (root / 'src/boot/boot.ben').read_text()


def section(text, start, end):
    return text.split(start, 1)[1].split(end, 1)[0]


def paths(text, pattern):
    return re.findall(pattern, text)


core_pattern = r'src/core/[\w]+\.c'
make_core = set(paths(section(make, 'BENDER_CORE_SOURCES=', 'BENDER_BOOT_SOURCES='), core_pattern))
meson_core_list = paths(section(meson, 'core_src = [', 'boot_src = ['), core_pattern)
meson_core = set(meson_core_list)
assert len(meson_core) == len(meson_core_list), 'duplicate Meson core source'
assert make_core <= meson_core, 'missing Make core sources: ' + repr(sorted(make_core - meson_core))
assert all((root / path).is_file() for path in meson_core), 'missing Meson core source file'

boot_names = re.findall(r'"([\w]+)"', section(boot, '(def- linalg-sources', '(each name linalg-sources'))
boot_linalg = ['src/linalg/' + name + '.ben' for name in boot_names]
deps = section(meson, "benderc = custom_target('benderc'", "output : 'bender.c'")
meson_linalg = paths(deps, r'src/linalg/[\w]+\.ben')
assert boot_linalg and boot_linalg == meson_linalg, 'Meson image dependencies differ from boot linalg inputs'
assert all((root / path).is_file() for path in boot_linalg), 'missing linalg source file'
print('Meson bootstrap source and linalg dependency static checks passed')
