#!/usr/bin/env python3
"""AI-authored regex-redux oracle comparison; no timings or port enrollment."""
import os
from pathlib import Path
import sys

from game_fasta_reference import checked_digest, render
from game_regex_reference import COUNTS, literal_motifs, reference

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run
from game_correctness_ports import port_commands, with_argument

STOCK = '''(defn count-patterns [bases patterns]
  (each p patterns
    (print (string (p 0) " " (length (peg/find-all (p 1) bases))))))'''
GREEDY = '''(defn count-patterns [bases patterns]
  (each p patterns
    (def scan (tuple '* (tuple 'any (tuple 'choice (tuple '* (p 1) '(constant true)) 1)) -1))
    (def hits (peg/match scan bases))
    (assert hits)
    (print (string (p 0) " " (length hits)))))'''
STAGE = '    (set text (string (peg/replace-all (pair 2) (pair 1) text))))'
DENSE = 65536


def count(stdout, pattern=0):
    return int(stdout.splitlines()[pattern].rsplit(b' ',1)[1])


def fixtures():
    large = render(400000)
    checked_digest(400000,large)
    raw = {
        'small':(HERE/'expected/input.1000.fa').read_bytes(), 'perf':large,
        'dense':b'>dense\n'+b'agggtaaagggtaaa\n'*DENSE,
        'split-lines':b'>split\naggg\ntaaa\nttt\naccct\n',
        'split-records':b'>one tHaN\naggg\n>two aND\ntaaa\na\n>three BY\ngggtaaa\n',
        'substitutions':b'>tHaN aND aN BY\ntHaNtHataNDcaNHaDHaSWaSaNaSatBY\nagggtaaagggtaaa\ntHaNacgBY\n',
        'split-substitutions':b'>aND\ntH\n>aN\na\nN\nx\na\n>BY\nND\ny\nB\nY\n',
        'empty-record':b'>empty\n', 'exact-tail':b'>tail\nagggtaaa\n',
        'short-tail':b'>tail\nagggtaa\n', 'uppercase':b'>case\nAGGGTAAATTTACCCT\n',
    }
    for i, pattern in enumerate(COUNTS):
        motifs = sorted(literal_motifs(pattern))
        key = next((x+y[n:] for n in range(7,0,-1) for x in motifs for y in motifs if x[-n:] == y[:n]),None)
        if key is None:
            raise ValueError(f'no overlap discriminator for {pattern!r}')
        raw[f'overlap-{i}'] = b'>overlap\n'+key+b'\n'
    return raw


def build_cases():
    cases = {}
    for label, data in fixtures().items():
        stock, greedy, lengths, replacements = reference(data)
        if label in ('small','perf'):
            name = 'regexredux.1000.out' if label == 'small' else 'perf/regex-redux.400000.out'
            if stock != greedy or stock != (HERE/'expected'/name).read_bytes():
                raise ValueError(f'{label}: canonical regex-redux output disagrees with the oracle')
        if label.startswith('overlap-'):
            index = int(label.split('-')[1])
            if (count(stock,index),count(greedy,index)) != (2,1):
                raise ValueError(f'{label}: failed overlap discriminator')
        if label == 'dense' and (count(stock),count(greedy),lengths[-1]) != (2*DENSE,DENSE,15*DENSE):
            raise ValueError('dense overlap or cleaned-length oracle drift')
        if label in ('split-lines','split-records') and (count(stock),count(greedy)) != (2,2):
            raise ValueError(f'{label}: missing cross-boundary match')
        if label in ('substitutions','split-substitutions') and not all(n > 0 for n in replacements):
            raise ValueError(f'{label}: fixture lost coverage of a substitution pass')
        cases[label] = (data,stock,greedy,lengths)
    return cases


def check(bender, native, work, env):
    ports = os.environ.get('REGEX_REDUX_PORTS','0')
    if ports not in ('0','1'):
        raise ValueError('REGEX_REDUX_PORTS must be 0 or 1')
    source = HERE/'regex-redux.ben'
    candidate = work/'regex-greedy.ben'
    candidate.write_text(replace_once(source.read_text(),STOCK,GREEDY))
    cases = build_cases()
    arms = {}
    for label, src, oracle in (('stock',source,1),('greedy',candidate,2)):
        image = work/f'{label}.img'
        build_image(bender,src,image,work,env,native)
        arms[label+' VM'] = ([bender,'--no-jit',src], oracle)
        arms[label+' AOT'] = ([image],oracle)
    if ports == '1':
        arms.update({name:(with_argument(name,cmd),2)
                     for name,cmd in port_commands('regex-redux',work,env).items()})
    for label, row in cases.items():
        for arm,(argv,oracle) in arms.items():
            check_output(run(argv,work,env,input_bytes=row[0],timeout=120),row[oracle],f'{label} {arm}')
    stage = work/'stage.ben'
    stage.write_text(replace_once(candidate.read_text(),STAGE,STAGE[:-1]+'\n    (eprint (length text)))'))
    for name in ('small','perf','substitutions','split-substitutions'):
        data, _, greedy, lengths = cases[name]
        z = run([bender,'--no-jit',stage],work,env,input_bytes=data,timeout=120)
        expected = b''.join(f'{n}\n'.encode() for n in lengths)
        if z.returncode or z.stdout != greedy or z.stderr != expected:
            raise ValueError(f'{name}: stage probe exit/output mismatch: {z.stderr[:400]!r}')
    print(f'Game regex-redux: {len(arms)*len(cases)} exact outputs, 9 overlap discriminators, 4 stage-length probes')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
