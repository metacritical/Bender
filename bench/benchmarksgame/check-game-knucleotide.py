#!/usr/bin/env python3
"""AI-authored k-nucleotide exact output and post-loop table checks (untimed)."""
import os
from pathlib import Path
import re
import sys

from game_fasta_reference import checked_digest, render
from game_knucleotide_reference import WIDTHS, MOTIFS, fixture, reference

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run
from game_correctness_ports import port_commands, with_argument

DUMP = '''# AI-authored observer: after counting, before returning the result.
(defn- dump-histogram [table width]
  (eprint "begin " width " " (length table))
  (eachp [key count] table (eprint key " " count))
  (eprint "end " width))

'''


def instrument(text):
    mark = '(defn count-kmers [bases k]'
    text = replace_once(text,mark,DUMP+mark)
    for tail in ('  table)', '  (get table pattern 0))'):
        mark = '    (++ i))\n'+tail
        text = replace_once(text,mark,'    (++ i))\n  (dump-histogram table k)\n'+tail)
    return text


def validate_dump(stderr, tables, label):
    data = iter(stderr.splitlines())
    buckets = 0
    for width in WIDTHS:
        expected = tables[width]
        count = len(expected)
        if next(data,None) != f'begin {width} {count}'.encode():
            raise ValueError(f'{label}: width {width}: wrong table header')
        seen = set()
        for _ in range(count):
            line = next(data,b'')
            item = re.fullmatch(rb'([ACGT]+) ([1-9][0-9]*)',line)
            if not item or len(item[1]) != width or item[1] in seen or expected[item[1]] != int(item[2]):
                raise ValueError(f'{label}: width {width}: unexpected bucket {line[:100]!r}')
            seen.add(item[1])
        if next(data,None) != f'end {width}'.encode():
            raise ValueError(f'{label}: width {width}: wrong table footer')
        buckets += count
    if next(data,None) is not None or not stderr.endswith(b'\n'):
        raise ValueError(f'{label}: trailing or truncated table dump')
    return buckets


def check(bender, native, work, env):
    want_ports = os.environ.get('KNUCLEOTIDE_PORTS','0')
    if want_ports not in ('0','1'):
        raise ValueError('KNUCLEOTIDE_PORTS must be 0 or 1')
    source = HERE/'k-nucleotide.ben'
    image = work/'stock.img'
    reuse = os.environ.get('KNUCLEOTIDE_TABLE_REUSE', '0')
    if reuse not in ('0', '1') or (reuse == '1' and not native):
        raise ValueError('KNUCLEOTIDE_TABLE_REUSE must be 0, or 1 with --native')
    env['BENDER_WPO_TABLE_REUSE'] = reuse
    build_image(bender,source,image,work,env,native)
    arms = {'VM':[bender,'--no-jit',source], 'AOT':[image]}
    variant = HERE/'variants/k-nucleotide-windows.ben'
    windows = work/'windows.img'
    build_image(bender,variant,windows,work,env,native)
    arms.update({'windows VM':[bender,'--no-jit',variant], 'windows AOT':[windows]})
    if want_ports == '1':
        arms.update({name:with_argument(name,cmd)
                     for name,cmd in port_commands('k-nucleotide',work,env).items()})
    probe = work/'histograms.ben'
    probe.write_text(instrument(source.read_text(encoding='utf-8')),encoding='utf-8')
    probe_image = probe.with_suffix('.img')
    build_image(bender,probe,probe_image,work,env,native)
    wprobe = work/'window-histograms.ben'
    wprobe.write_text(DUMP + replace_once(variant.read_text(encoding='utf-8'),
                      '  tab)', '  (dump-histogram tab width)\n  tab)'), encoding='utf-8')
    wimage = wprobe.with_suffix('.img')
    build_image(bender,wprobe,wimage,work,env,native)
    probes = {'VM':[bender,'--no-jit',probe], 'AOT':[probe_image],
              'windows VM':[bender,'--no-jit',wprobe], 'windows AOT':[wimage]}
    small = (HERE/'expected/input.1000.fa').read_bytes()
    large = render(400000)
    checked_digest(400000,large)
    tie_wrap, bases = fixture()
    cases = (
        ('tie-wrap',tie_wrap,None,len(bases),1053,312),
        ('small',small,'knucleotide.1000.out',5000,34961,12970),
        ('perf',large,'perf/k-nucleotide.400000.out',2000000,13999961,282445),
    )
    checked_buckets = 0
    for label, data, oracle, n, logical, distinct in cases:
        expected, tables = reference(data)
        if oracle and expected != (HERE/'expected'/oracle).read_bytes():
            raise ValueError(f'{label}: independent output disagrees with tracked reference')
        if (sum(tables[1].values()) != n or sum(sum(t.values()) for t in tables.values()) != logical
                or sum(map(len,tables.values())) != distinct):
            raise ValueError(f'{label}: independent logical table summary differs')
        if label == 'tie-wrap' and (len(set(tables[1].values())) != 1 or len(set(tables[2].values())) == len(tables[2])
                or any(tables[len(m)][m] == 0 for m in MOTIFS)):
            raise ValueError('fixture lost tie ordering or motif coverage')
        for arm, argv in arms.items():
            z = run(argv,work,env,input_bytes=data,timeout=150)
            check_output(z,expected,f'{label} {arm}')
        for mode, argv in probes.items():
            z = run(argv,work,env,input_bytes=data,timeout=150)
            if z.returncode or z.stdout != expected:
                raise ValueError(f'{label} {mode} histogram probe: exit {z.returncode}, stderr tail {z.stderr[-300:]!r}')
            checked_buckets += validate_dump(z.stderr,tables,f'{label} {mode}')
    print(f'Game k-nucleotide: {len(cases)*len(arms)} exact outputs, '
          f'{len(cases)*len(probes)*len(WIDTHS)} Bender tables, {checked_buckets:,} exact buckets')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
