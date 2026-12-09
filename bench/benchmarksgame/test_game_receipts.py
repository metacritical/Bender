#!/usr/bin/env python3
"""AI-authored synthetic test: actual Game writer, zero child processes."""
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace

from game_receipt_audit import ARMS, CASES, H, J, audit


def no_child(event, args):
    if event in ('subprocess.Popen', 'os.system', 'os.exec', 'os.posix_spawn',
                 'os.fork', 'os.forkpty', 'os.spawn', 'pty.spawn'):
        raise AssertionError(f'real process launch prohibited: {event}')


def check(ok, label):
    if not ok:
        raise AssertionError(label)


def reject(fn, fragment, error=ValueError):
    try:
        fn()
    except error as exc:
        check(fragment in str(exc), f'wanted {fragment!r}, got {exc}')
    else:
        raise AssertionError(f'accepted malformed receipt: {fragment}')


def replay(root, mode, *, inputs=False, fixtures=None, sample_offset=0, elapsed_offset=0):
    root.mkdir()
    file = Path(__file__).with_name('compare-languages.py')
    spec = importlib.util.spec_from_file_location('game_writer', file)
    g = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(g)
    manifest = dict(arms=list(ARMS), programs=list(CASES), files={}, measurement=None,
                    toolchains={x:{'path':f'/synthetic/{x}'} for x in ('julia','sbcl','sbcl-best')})
    g.t.ENV = {'LC_ALL':'C','BENDER_NO_PROFILE':'1','JULIA_NUM_THREADS':'1'}
    data_dir = root if fixtures is None else fixtures
    data_dir.mkdir(exist_ok=True)
    def fixture_file(path, data):
        try:
            with path.open('xb') as fp:
                fp.write(data)
        except FileExistsError:
            check(path.read_bytes() == data,'shared synthetic input drift')

    oracles, commands, by_argv, outputs = {}, {}, {}, {}
    for i, case in enumerate(CASES):
        data = outputs[case] = f'synthetic output {case}\n'.encode()
        path = data_dir/(case+'.out')
        fixture_file(path,data)
        digest = g.t.sha(path)
        if i % 2:
            path = data_dir/(case+'.sha256')
            fixture_file(path,(digest.upper()+'  fake.out\n').encode())
        inp = None
        if g.t.CASES[case][1] is None:
            inp = data_dir/(case+'.in')
            fixture_file(inp,f'synthetic input {case}\n'.encode())
        oracles[case] = (path,inp)
        commands[case] = {}
        for arm in ARMS:
            argv, env = g.command(root,manifest,case,arm,'perf')
            commands[case][arm] = (argv,env)
            key = (tuple(argv),env.get('BENCH_FASL'))
            check(key not in by_argv,'ambiguous synthetic command')
            by_argv[key] = (case,arm)
    # Independently prepared fixture pins, captured before the writer runs.
    manifest['files'] = {str(p):H(p) for pair in oracles.values() for p in pair if p is not None}
    g.t.save(root/'manifest.json',manifest)
    baseline = J(root/'manifest.json')
    g.ref = lambda case, size: (oracles[case][0], hashlib.sha256(outputs[case]).hexdigest())
    g.input_path = lambda case, size: oracles[case][1]
    times = iter(range(sample_offset+1000,sample_offset+10000000,1000))
    stats = dict(preflight=0, attempts=0, calls=0)
    dirty = {0,3} if mode == 'retry' else {0,1} if mode == 'double' else set()

    def ps(argv, *, text):
        check(text,'expected text ps output')
        if argv == ['ps','-axo','pid=,pcpu=,command=']:
            stats['preflight'] += 1
            return ('900 40.0 WindowServer\n901 30.0 WebKit WebContent\n'
                    + ('902 36.0 unrelated\n' if mode == 'preflight' else ''))
        check(argv == ['ps','-axo','pid=,ppid=,pcpu=,command='],'unexpected ps command')
        return ('1111 1 90.0 runner\n1112 1111 90.0 child\n1113 1112 90.0 grandchild\n'
                '900 1 30.0 WindowServer\n901 1 30.0 WebKit WebContent\n903 1 15.0 threshold\n'
                + ('902 1 36.0 unrelated\n' if stats['attempts']-1 in dirty else ''))

    def run(argv, **kw):
        if argv == ['lsof','-p','901']:
            return SimpleNamespace(stdout='dev.antoncode.anton')
        env = kw['env']
        case, arm = by_argv[(tuple(argv),env.get('BENCH_FASL'))]
        check((argv,env) == commands[case][arm] and kw['timeout'] == 120,'command drift')
        inp = oracles[case][1]
        check(kw['stdin'].read() == (inp.read_bytes() if inp else b''),'stdin drift')
        stats['calls'] += 1
        kw['stdout'].write(outputs[case])
        if arm in ('sbcl','sbcl-best'):
            kw['stderr'].write(b'kernel_s=0.000001000\n')
        return SimpleNamespace(returncode=0)

    fake_sub = SimpleNamespace(run=run, check_output=ps, TimeoutExpired=subprocess.TimeoutExpired)
    g.subprocess = g.t.subprocess = fake_sub
    g.os = SimpleNamespace(getpid=lambda:1111, getloadavg=lambda:(1.,2.,3.))
    g.time = SimpleNamespace(sleep=lambda _:None, time_ns=lambda:next(times))
    # Dirty attempts and the first clean warmup get distinguishable durations.
    ticks = 0
    duration = 0

    def synthetic_clock():
        nonlocal ticks, duration
        ticks += 1
        if ticks % 2:
            duration = 9999 if stats['attempts']-1 in dirty | {0, 1} else 1000+elapsed_offset
            return ticks*10000
        return (ticks-1)*10000 + duration

    g.t.time = SimpleNamespace(perf_counter_ns=synthetic_clock)
    sampler = g.PairSampler

    class Synchronous:
        def __init__(self):
            self.inner = sampler()
            self.inner.stop_event = SimpleNamespace(is_set=lambda:bool(self.inner.samples), wait=lambda _:None)

        def start(self):
            stats['attempts'] += 1
            self.inner._run()

        def finish(self):
            check(self.inner.error is None and len(self.inner.samples) == 1,'bad sample')
            return self.inner.samples

    g.PairSampler = Synchronous
    args = SimpleNamespace(resume=False,size='perf',pairs=6,per_language_timeout=120,
                           skip_config=None,skip_quiet_check=False)
    measure = lambda:g.measure(root,args,list(ARMS),list(CASES))
    with contextlib.redirect_stdout(io.StringIO()):
        if mode == 'preflight':
            reject(measure,'quiet check failed',RuntimeError)
            check(stats['calls'] == 0 and stats['preflight'] == 120 and not (root/'trials').exists(),
                  'preflight failure wrote trials')
            return None
        measure()
    check(stats['preflight'] == 120 and stats['calls'] == (390 if mode == 'retry' else 384),
          'writer schedule drift')
    return (baseline,commands,oracles) if inputs else lambda:audit(root,commands,oracles)


def mutations(root, reader):
    def alter(path, fn, expected):
        original = path.read_bytes()
        try:
            path.write_bytes(fn(original))
            reject(reader,expected)
        finally:
            path.write_bytes(original)

    def json_edit(file, fn, expected):
        def transform(blob):
            item = json.loads(blob)
            fn(item)
            return json.dumps(item).encode()
        alter(file,transform,expected)

    path = root/'results.json'
    row = root/'trials/fasta'
    alter(path,lambda s:b'{"nonfinite":1e400,'+s[1:],'nonfinite JSON')
    alter(path,lambda s:b'{"fasta":null,'+s[1:],'duplicate JSON key')
    json_edit(path,lambda obj:obj['fasta']['runs'].reverse(),'arm rotation')
    json_edit(path,lambda obj:obj.pop('nbody'),'program rows')
    json_edit(root/'manifest.json',lambda obj:obj['measurement'].update(preflight_mode='pair-guarded'),
              'measurement scope')
    alter(row/'000-0-julia.stdout',lambda s:s+b'X','raw output mismatch')
    alter(row/'000-0-sbcl.stderr',lambda s:s+s,'SBCL marker mismatch')
    extra = row/'unexpected.log'
    extra.touch()
    try:
        reject(reader,'extra attempt, arm or file')
    finally:
        extra.unlink()


def main():
    sys.addaudithook(no_child)
    with TemporaryDirectory(prefix='bender-synthetic-game-format-') as directory:
        root = Path(directory)
        good = replay(root/'retry','retry')
        result = good()
        check(set(result) == set(CASES), 'rows missing')
        check(sum(x['retries_including_warmup'] for x in result.values()) == 2,'wrong retry total')
        for row in result.values():
            samples = row['raw_elapsed_ns']
            check(set(samples) == set(ARMS) and all(v == dict.fromkeys(range(6),1000) for v in samples.values()),
                  'warmup/dirty samples entered the clean dataset')
        mutations(root/'retry',good)
        reject(replay(root/'double','double'),'no clean whole-block attempt')
        replay(root/'preflight','preflight')
    print('Game receipt replay: 9 synthetic rows, 2 retries, 10 refusal controls, no child processes or scores')


if __name__ == '__main__':
    main()
