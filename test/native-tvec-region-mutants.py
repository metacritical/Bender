#!/usr/bin/env python3
"""AI-authored generated-C negative controls; pass focused-driver output root.
Run from the source worktree after suite-native-tvec-resident.sh.
VM output remains the oracle; boxed generated C is never modified.
"""
import pathlib
import subprocess
import sys

root = pathlib.Path(sys.argv[1]).resolve()
source = root / 'native-tvec-resident-1-native/native.c'
original = source.read_text()

def check(name, text):
    assert text != original
    source.write_text(text)
    target = root / (name + '-run')
    subprocess.run(['cc', '-O2', '-ffp-contract=off',
                    '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_NATIVE_EXECUTORS',
                    '-Isrc/include', '-Isrc/conf',
                    str(root / 'native-tvec-resident-1.c'), str(source),
                    'build/libbender.a', '-lm', '-ldl', '-lpthread',
                    '-o', str(target)], check=True)
    result = subprocess.run([str(target)], capture_output=True)
    body = b'\n'.join(line for line in result.stdout.splitlines()
                      if not line.startswith((b'image-executor ', b'native_init: '))) + b'\n'
    assert result.returncode or body != (root / 'native-tvec-resident.vm').read_bytes(), name + ' survived'
    print(name + ' caught')

try:
    check('nan', original.replace('bender_unwrap_number(bender_wrap_number_safe(((double *)rv',
                                  '(((double *)rv').replace('->data)[idx]));', '->data)[idx]);'))
    check('s32-range', original.replace(
        'if ((!sign && neg) || u > (sign && !neg ? limit - 1 : limit))',
        'if (v->kind != TV_S32 && ((!sign && neg) || u > (sign && !neg ? limit - 1 : limit)))'))
    text = original
    for kind in ['TV_F64', 'TV_S32']:
        start = text.index('NR' + kind + '_5:;', text.index('static BenderNativeStep nx_4('))
        end = text.index('NR' + kind + '_9:;', start)
        part = text[start:end]
        needle = 'if (tv_try_store(rv0, idx, bender_wrap_number(nr5))) {'
        assert part.count(needle) == 2
        # Save the first write's value; emit second write before first write.
        # Keep the intervening read where it was, making order observable.
        part = part.replace(needle, 'saved_store = nr5; if (0) {', 1)
        pos = part.rfind(needle)
        part = part[:pos] + part[pos:].replace(needle,
            'if (tv_try_store(rv0, idx, bender_wrap_number(nr5)) || '
            'tv_try_store(rv0, idx, bender_wrap_number(saved_store))) {', 1)
        text = text[:start] + part + text[end:]
    text = text.replace('double nr2 = 0;', 'double nr2 = 0; double saved_store = 0;')
    check('store-swap', text)
finally:
    source.write_text(original)
