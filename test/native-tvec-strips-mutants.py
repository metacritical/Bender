#!/usr/bin/env python3
"""AI-authored exact-strip negative controls. Argument: focused strip artifact root."""
import pathlib
import subprocess
import sys
root = pathlib.Path(sys.argv[1]).resolve()
source = root / 'quantum/native.c'
original = source.read_text()
mutants = {
    'miscount-A': original.replace('++nra;', 'nra += 2;'),
    'consume-skipped': original.replace('bender_native_poll_consume(nra);', '(void)nra;'),
    'room-skipped': original.replace('!bender_native_poll_room(', '!room_always('),
    'wrong-poll-PC': original.replace('NX_EXIT(9,BENDER_NATIVE_INTERRUPT)', 'NX_EXIT(3,BENDER_NATIVE_INTERRUPT)'),
}
# Disable HEAD's immediate write-through only in resident strip bodies;
# retain map-based leave/latch flushes, so this tests the semantic fix itself.
import re
parts = re.split(r'(NRTV_(?:F64|S32)_\d+:;)', original)
removed = 0
for i in range(2, len(parts), 2):
    parts[i], n = re.subn(r'(?m)^s\[\d+\] = bender_wrap_(?:number|boolean|nil)\([^\n]*\);\n(?=NX_TICK)', '', parts[i])
    removed += n
assert removed, 'no immediate write-through found'
mutants['strip-writethrough-disabled'] = ''.join(parts)
try:
    for name, text in mutants.items():
        assert text != original, name
        if name == 'room-skipped':
            text = '#define room_always(N) 1\n' + text
        source.write_text(text)
        target = root / (name + '-run')
        subprocess.run(['cc', '-O1', '-g', '-ffp-contract=off',
                        '-DBENDER_NATIVE_EXECUTORS', '-DBENDER_QUANTUM_BUDGET=1', '-DEXPECT_STRIPS',
                        '-Isrc/include', '-Isrc/conf', '-Isrc/core',
                        '-DNATIVE_EXECUTOR_C="' + str(source) + '"',
                        'test/native-tvec-region-quantum.c', str(root / 'count.o'),
                        '-lm', '-ldl', '-lpthread', '-o', str(target)], check=True)
        result = subprocess.run([str(target)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
        assert result.returncode, name + ' survived'
        print(name + ' caught: ' + result.stderr.decode().splitlines()[0])
finally:
    source.write_text(original)
