"""AI-authored small preflight for the mandatory ordinary callback fixture.
No target execution; fail explicitly on missing or mismatched amalgamation.
"""
from pathlib import Path
import sys
if not __debug__ or sys.flags.optimize:
    raise SystemExit('callback refresh build gate requires Python assertions; remove -O/PYTHONOPTIMIZE')
root = Path(__file__).resolve().parent.parent
required = ['build/c/bender.c', 'build/bender.h', 'build/libbender.a',
            'build/.native-executors-mode', 'src/core/vm.c']
for name in required:
    path = root / name
    if not path.is_file() or not path.stat().st_size:
        raise SystemExit('callback refresh requires matching full amalgamated build: ' + name)
text = (root / 'build/c/bender.c').read_text()
start = '#line 0 "src/core/vm.c"\n'
end = '/* src/core/wrap.c */'
if text.count(start) != 1 or text.count(end) != 1:
    raise SystemExit('callback refresh requires full amalgamation, not image-only/BENDER_NO_AMALG')
segment = text.split(start, 1)[1].split(end, 1)[0].strip()
if segment != (root / 'src/core/vm.c').read_text().strip():
    raise SystemExit('callback refresh generated VM source is stale or mismatched; rebuild first')
print('AI-authored callback fixture generated-source correspondence passed')
