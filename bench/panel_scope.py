#!/usr/bin/env python3
"""AI-authored advisory inventory. Does not run or accept benchmark timings."""
import ast
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'bench'),str(ROOT/'bench/benchmarksgame')]
from game_receipt_audit import ARMS, CASES, J, need
from game_work_policy import report as game_work
from micro_fib_policy import review as fib_review
from micro_parse_policy import review as parse_review
from micro_quicksort_policy import review as quicksort_review
from micro_scalar_policy import reviews as scalar_reviews

MICRO = ('recursion_fibonacci','parse_integers','userfunc_mandelbrot','recursion_quicksort',
         'iteration_pi_sum','matrix_statistics','matrix_multiply','print_to_file')
GAME = ('fasta','binary-trees','mandelbrot','revcomp','k-nucleotide','regex-redux','nbody','spectralnorm','fannkuch')
EXTENDED = ('binarytrees','merkletrees','nbody','spectral-norm','fannkuch-redux','nsieve','lru',
            'coro-prime-sieve','json-serde','sha256','opensimplex')
COMPARATORS = ('julia','sbcl','c','rust')
SERIAL = 'sbcl-upstream-serial-branch'
MICRO_SOURCES = dict(zip(COMPARATORS,('julia/perf.jl','sbcl/perf.lisp','c/perf.c','rust/src/main.rs')))


def check_order(actual, reviewed, panel):
    reviewed = tuple(reviewed)
    need(len(set(reviewed)) == len(reviewed) and tuple(actual) == reviewed,
         f'{panel}: canonical row coverage or order drift')


def cell(arm, classification, reason, **metadata):
    target = None
    if classification in ('logical-work','matched-work','separate-variant'):
        target = ({'op':'<=','ratio':'6/5','provisional':True} if arm in ('c','rust') else
                  {'op':'<','ratio':'1','provisional':False})
    return {**metadata,'classification':classification,'reason':reason,'measurement':'not-enrolled',
            'target':target,'accepted_win':False}


def micro_panel(root):
    micro = root/'bench/micro'
    source = ast.parse((micro/'panel/analyze.py').read_text(encoding='utf-8'))
    bindings = [n.value for n in source.body if isinstance(n,ast.Assign) and
                any(isinstance(t,ast.Name) and t.id == 'ROWS' for t in n.targets)]
    need(len(bindings) == 1,'micro: expected one literal row list')
    check_order(ast.literal_eval(bindings[0]),MICRO,'micro')
    upstream = micro/'upstream'
    reviews = {'recursion_fibonacci':fib_review(upstream),'parse_integers':parse_review(upstream),
               'recursion_quicksort':quicksort_review(upstream),**scalar_reviews(upstream)}
    rows = {}
    for name in MICRO:
        detail = ('Pin RNG, draw order, matrix data, operation, and effective BLAS/library thread settings.'
                  if name.startswith('matrix_') else 'Pin per-row work, exact result and equivalent warm timing boundaries.')
        work = reviews.get(name)
        checked = work.pop('comparators') if work is not None else None
        comparators = {}
        for arm, source in MICRO_SOURCES.items():
            need((micro/'upstream'/source).is_file(),f'missing stock comparator source: {source}')
            metadata = checked[arm] if checked is not None else {
                'classification':'work-review-pending','reason':detail}
            comparators[arm] = cell(arm,port='stock upstream '+source,**metadata)
        rows[name] = {'comparators':comparators}
        if work is not None:
            rows[name]['source_work'] = work
    return {'metric':'warm in-process self-time; not whole-process wall time','rows':rows}


def game_panel(root):
    game = root/'bench/benchmarksgame'
    check_order(CASES,GAME,'game')
    p = game_work(game,game/'game-reviewed-sources.sha256')
    rows = {}
    for case, row in p['rows'].items():
        check_order(row['comparators'],ARMS[1:],'game comparator')
        rows[case] = {**row,'comparators':{arm:cell(arm,**data) for arm,data in row['comparators'].items()}}
    return {'metric':'whole-process elapsed; cold Julia','review_scope':p['historical_profile'],'rows':rows}


def extension_pins(base):
    pins = {}
    pinfile = base/'panel-reviewed-sources.sha256'
    need(sha256(pinfile.read_bytes()).hexdigest() == '45475b9a95ae7fedbe9332a2444c69c4045c00b70485fb57c7e664f7084ee9c8',
         'extended review pin list drift')
    for line in pinfile.read_text(encoding='utf-8').splitlines():
        if line.startswith('#') or not line:
            continue
        m = re.fullmatch(r'([0-9a-f]{64})  ([\w./-]+)',line,flags=re.ASCII)
        need(m is not None,'invalid extended review pin record')
        digest, name = m.groups()
        parts = Path(name).parts
        need(parts and all(k not in ('.','..','/') for k in parts) and '/'.join(parts) == name
             and name not in pins,'invalid or duplicate extended review path')
        path = base/name
        need(path.is_file() and path.resolve() == path and sha256(path.read_bytes()).hexdigest() == digest,
             f'extended review source/reference drift: {name}')
        pins[name] = digest
    need(len(pins) == 152 and {'manifest.json','panel-work-policy.json'} <= pins.keys(),
         'incomplete extended review pin list')
    return pins


def extended_panel(root):
    base = root/'bench/micro/extended'
    pins = extension_pins(base)
    man, book = J(base/'manifest.json'),J(base/'panel-work-policy.json')
    check_order(man['benchmarks'],EXTENDED,'extended')
    check_order(book,EXTENDED,'extended work review')
    entries = {}
    for entry in man['entries']:
        ident = entry['id']
        need(ident not in entries,f'duplicate manifest entry {ident}')
        entries[ident] = entry
    rows = {}
    for name, spec in man['benchmarks'].items():
        comparators = {}
        arms = COMPARATORS + ((SERIAL,) if name in ('fannkuch-redux','spectral-norm') else ())
        need(book[name].keys() <= {*arms,'default'},f'unreviewed comparator policy: {name}')
        for arm in arms:
            ident = f'{name}/{"sbcl" if arm == SERIAL else arm}'
            entry = entries[ident]
            status, reason = book[name].get(arm,book[name].get('default',(None,None)))
            need(status in ('matched-work','inequivalent','missing','separate-variant'),f'missing work review: {name}/{arm}')
            if arm == 'sbcl' and not entry['single_thread']:
                need(status == 'missing',f'stock threaded entry marked comparable: {ident}')
            variant = f'{ident} ({entry["srcs"]})'
            if arm == SERIAL:
                variant += ', reviewed serial reader branch; not the stock entry'
            comparators[arm] = cell(arm,status,reason,port=variant,manifest_id=ident)
        need(all(v in pins for v in spec['expected'].values()),f'unpinned extended oracle: {name}')
        rows[name] = {'args':spec['bench'],'oracle':spec['expected']['bench'],
                      'comparison':spec['cmp'],'comparators':comparators}
    return {'metric':'whole-process elapsed including startup; not warm Julia',
            'review_scope':'historical R31 source-level work review only','source_reference_pins':len(pins),'rows':rows}


def report(root=ROOT):
    root = Path(root).resolve(strict=True)
    panels = {'micro':micro_panel(root),'game':game_panel(root),'extended':extended_panel(root)}
    for panel in panels.values():
        panel['classifications'] = dict(Counter(cell['classification'] for row in panel['rows'].values()
                                               for cell in row['comparators'].values()))
    return {'scope':'advisory row inventory; no enrolled runtime, measurements or wins',
            'accepted_wins':0,'panels':panels}


if __name__ == '__main__':
    print(json.dumps(report(),indent=2,allow_nan=False))
