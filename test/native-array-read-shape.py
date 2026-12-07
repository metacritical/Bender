#!/usr/bin/env python3
"""AI-authored shape gate for the opt-in callable array (and buffer) read."""
import re
import sys
from pathlib import Path

off, on = (Path(p).read_text() for p in sys.argv[1:])
assert 'BenderArray *nxa_' not in off, 'switch-off generated array fast path'
assert 'BenderBuffer *nxb_' not in off, 'switch-off generated buffer fast path'
# The switch emits two guarded reads per ladder site, back to back and before
# the generic container helper: the array read and (Phase 3h) the inline
# buffer read. Both use the same key operand, exit PC, destination slot and
# continuation PC.
pattern = re.compile(
    r'    if \(bender_checktype\(nxcallee_, BENDER_ARRAY\) && nxargc_ == 1 && bender_checkint\(([^\n]+)\)\) \{\n'
    r'      BenderArray \*nxa_ = bender_unwrap_array\(nxcallee_\);\n'
    r'      int32_t nxai_ = bender_unwrap_integer\(\1\);\n'
    r'      if \(\(uint32_t\)nxai_ < \(uint32_t\)nxa_->count\) \{\n'
    r'        Bender nxav_ = nxa_->data\[nxai_\];\n'
    r'        if \(bender_native_poll\(1\)\) \{ NX_EXIT\((\d+), BENDER_NATIVE_INTERRUPT\); \}\n'
    r'        s\[(\d+)\] = nxav_;\n'
    r'        f->stacktop = f->stackstart;\n'
    r'        goto L(\d+);\n'
    r'      \}\n    \}\n'
    r'    if \(bender_checktype\(nxcallee_, BENDER_BUFFER\) && nxargc_ == 1 && bender_checkint\(\1\)\) \{\n'
    r'      BenderBuffer \*nxb_ = bender_unwrap_buffer\(nxcallee_\);\n'
    r'      int32_t nxbi_ = bender_unwrap_integer\(\1\);\n'
    r'      if \(\(uint32_t\)nxbi_ < \(uint32_t\)nxb_->count\) \{\n'
    r'        Bender nxbv_ = bender_wrap_integer\(nxb_->data\[nxbi_\]\);\n'
    r'        if \(bender_native_poll\(1\)\) \{ NX_EXIT\(\2, BENDER_NATIVE_INTERRUPT\); \}\n'
    r'        s\[\3\] = nxbv_;\n'
    r'        f->stacktop = f->stackstart;\n'
    r'        goto L\4;\n'
    r'      \}\n    \}\n'
    r'(?=    Bender nxco_;\n    if \(bender_native_container_call_fast\()')
matches = list(pattern.finditer(on))
assert matches, 'no complete guarded array/buffer read emitted'
for m in matches:
    assert int(m[4]) == int(m[2]) + 1, 'incorrect continuation PC'
assert on.count('BenderArray *nxa_') == len(matches), 'unrecognised guarded array shape'
assert on.count('BenderBuffer *nxb_') == len(matches), 'unrecognised guarded buffer shape'
assert pattern.sub('', on) == off, 'switch changed unrelated generated C'
print(f'AI-authored array/buffer shape gate: {len(matches)} sites; switch-off matches stripped switch-on')
