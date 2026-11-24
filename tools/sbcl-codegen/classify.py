#!/usr/bin/env python3
"""AI-authored heuristic grep leads, not semantic proof of generated code."""
import argparse
import json
import re
from pathlib import Path

INSN = re.compile(r'^;\s*([0-9A-F]+):\s*(?:L\d+:\s*)?[0-9A-F]{8}\s+([A-Z][A-Z0-9.]*)\s*(.*)$')
LABEL = re.compile(r'^;\s*([0-9A-F]+):\s*(L\d+):')
GENERIC = re.compile(r'GENERIC-(?:\+|-|\*|/|<|>|=)|TWO-ARG-', re.I)
ALLOC = re.compile(r'ALLOC-TRAMP|LIST-ALLOC-TRAMP|MAKE-DOUBLE-FLOAT|ALLOCATE-VECTOR-ON-HEAP', re.I)
CHECK = re.compile(r'\b(?:TST|TBZ|TBNZ|CMP|CMN)\b|WIDETAG|TYPE-ERROR|OBJECT-NOT', re.I)

def classify(path):
    # Inline-declared functions contain two requested views of the same code.
    text = path.read_text().split(';;; (disassemble (function ', 1)[0]
    lines = text.splitlines()
    insns = [(i, m) for i, line in enumerate(lines) if (m := INSN.match(line))]
    labels = {m.group(2): int(m.group(1), 16) for line in lines if (m := LABEL.match(line))}
    generic = [line for line in lines if GENERIC.search(line)]
    alloc = [{'kind': 'named allocation lead', 'line': line} for line in lines if ALLOC.search(line)]
    calls, checks, backedges = [], [], []
    for i, m in insns:
        address, op, operands = m.groups()
        line = lines[i]
        if CHECK.search(line):
            checks.append(line)
        if op in ('BL', 'BLR'):
            start = max(0, i - 8)
            for previous, pm in insns:
                if start <= previous < i and pm.group(2) in ('BL', 'BLR'):
                    start = previous + 1
            context = '\n'.join(lines[start:i+1])
            references = [s.strip() for s in lines[start:i] if 'FDEFN' in s or 'SB-VM::' in s or 'SB-IMPL::' in s]
            kind = 'full call via FDEFN' if 'FDEFN' in context else 'local/assembly or unresolved'
            calls.append({'kind': kind, 'line': line, 'possible_targets': references})
        if (op.startswith('B') or op in ('CBZ', 'CBNZ', 'TBZ', 'TBNZ')) and op not in ('BL', 'BLR'):
            target = re.search(r'\bL\d+\b', operands)
            if target and target.group() in labels and labels[target.group()] < int(address, 16):
                backedges.append(line)
        if op in ('LDR', 'LDP') and re.search(r'(?:mixed|cons|boxed|unboxed)-tlab.*free-pointer', line, re.I):
            window = lines[i:i+14]
            # SBCL ARM64 often emits MOVZ header-register, immediate; STR
            # header-register, [allocation pointer], without a widetag comment.
            header = any(re.search(r'\b(?:WIDETAG|HEADER)\b', s, re.I) for s in window)
            header |= any(re.search(r'\bMOVZ?\s+(\w+),\s*#\d+', s) and
                          any(re.search(r'\bSTR\s+' + re.search(r'\bMOVZ?\s+(\w+)', s).group(1) + r',\s*\[', t)
                              for t in window[j+1:j+4]) for j, s in enumerate(window))
            if header and any(re.search(r'\bSTR\w*\b.*\[THREAD', s) for s in window):
                alloc.append({'kind': 'possible inline alloc', 'lines': window})
    return {'instruction_count': len(insns), 'generic_arith_hits': generic, 'alloc_leads': alloc,
            'call_sites': calls, 'full_call_sites': [c for c in calls if c['kind'] == 'full call via FDEFN'],
            'residual_checks': checks, 'backedges': backedges, 'verdict': 'lead'}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out', required=True, type=Path)
    p.add_argument('manifests', nargs='*', type=Path)
    args = p.parse_args()
    manifests = args.manifests or sorted(args.out.glob('*/manifest.json'))
    rows = []
    for path in manifests:
        manifest = json.loads(path.read_text())
        for fn in manifest['functions']:
            data = classify(path.parent / fn['disassembly'])
            rows.append({'source': path.parent.name, 'function': fn['name'],
                         'disassembly': str((path.parent / fn['disassembly']).relative_to(args.out)),
                         'notes': str((path.parent / fn['notes']).relative_to(args.out)), **data})
    (args.out / 'summary.json').write_text(json.dumps({'disclaimer': 'Heuristic grep leads, not proof.', 'functions': rows}, indent=2) + '\n')
    md = ['# SBCL codegen lead summary', '', 'AI-generated heuristic grep leads, not proof. Checks include broad comparison instructions; calls and allocation patterns require manual review. Inline functions are counted once, despite their two disassembly views.', '', '| Source | Function | Instructions | Generic arithmetic | Allocation leads | Full calls | Residual checks | Backedges | Verdict |', '|---|---|---:|---:|---:|---:|---:|---:|---|']
    for r in rows:
        md.append(f"| {r['source']} | {r['function']} | {r['instruction_count']} | {len(r['generic_arith_hits'])} | {len(r['alloc_leads'])} | {len(r['full_call_sites'])} | {len(r['residual_checks'])} | {len(r['backedges'])} | lead |")
    (args.out / 'summary.md').write_text('\n'.join(md) + '\n')

if __name__ == '__main__':
    main()
