#!/usr/bin/env python3
"""AI-authored process microstudy. Run: python3 ... --measure ROOT; or --analyze JSON."""
import argparse, hashlib, json, math, os, platform, re, statistics, subprocess
from pathlib import Path
ARMS = ['source', 'plain', 'native', 'sbcl-script', 'sbcl-fasl']
COUNTS = [1, 1000, 10000, 100000]

def digest(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()

def measure(root):
    root = Path(root).resolve(); src = root / 'src'; sbcl = Path('/opt/homebrew/bin/sbcl')
    modes = ['bender-source', 'bender-aot', 'bender-native', 'sbcl', 'sbcl']
    binaries = [src/'build/bender', root/'p1-aot', root/'p1-native', sbcl, sbcl]
    runners = [src/'bench/ttfx-kernels/run_p1.py']*4 + [root/'faslfixture/bench/ttfx-kernels/run_p1.py']
    files = [*binaries[:3], sbcl, src/'bench/ttfx-kernels/p1.ben', src/'bench/ttfx-kernels/p1.lisp', src/'bench/ttfx-kernels/run_p1.py', src/'bench/ttfx-kernels/p1_oracle.py', root/'p1.fasl', runners[4], root/'faslfixture/bench/ttfx-kernels/p1.lisp']
    env = os.environ.copy(); env['BENDER_NO_PROFILE'] = '1'
    for k in ('BENDER_PROFILE', 'BENDER_PROFILE_OUT', 'BENDER_AUTO_PGO'): env.pop(k, None)
    rows = []
    # 10 timed blocks, each count in alternating direction and each arm in every position twice.
    for block in range(-2, 10):
        counts = COUNTS if block % 2 == 0 else COUNTS[::-1]
        for n in counts:
            order = list(range(5)); shift = block % 5; order = order[shift:] + order[:shift]
            if (block // 5) % 2: order.reverse()
            for pos, j in enumerate(order):
                cmd = ['python3', str(runners[j]), '--mode', modes[j], '--binary', str(binaries[j]), '--iterations', str(n), '--warmups', '0', '--samples', '1']
                p = subprocess.run(cmd, cwd=src, env=env, capture_output=True, text=True, check=True)
                m = re.fullmatch(r'sample wall_s=([0-9.]+) kernel_s=([0-9.]+) validated=9\n', p.stdout)
                if not m: raise RuntimeError((cmd, p.stdout, p.stderr))
                rows.append(dict(block=block, count=n, position=pos, arm=ARMS[j], wall=float(m[1]), kernel=float(m[2])))
    data = dict(head=subprocess.check_output(['git','rev-parse','HEAD'], text=True).strip(), root=str(root), platform=platform.platform(), python=platform.python_version(), sbcl_version=subprocess.check_output([str(sbcl),'--version'],text=True).strip(), hashes={str(p):digest(p) for p in files}, rows=rows)
    print(json.dumps(data, indent=2))

def analyze(path):
    d=json.loads(Path(path).read_text()); rows=[r for r in d['rows'] if r['block']>=0]
    assert len(rows)==200 and all(sum(1 for r in rows if r['arm']==a and r['count']==n)==10 for a in ARMS for n in COUNTS)
    for a in ARMS:
        print('\n'+a)
        for metric in ('wall','kernel'):
            y=[statistics.mean(r[metric] for r in rows if r['arm']==a and r['count']==n) for n in COUNTS]
            xm=statistics.mean(COUNTS); ym=statistics.mean(y); slope=sum((x-xm)*(v-ym) for x,v in zip(COUNTS,y))/sum((x-xm)**2 for x in COUNTS); intercept=ym-slope*xm
            pred=[intercept+slope*x for x in COUNTS]; ss=sum((v-ym)**2 for v in y); r2=1-sum((v-p)**2 for v,p in zip(y,pred))/ss if ss else float('nan')
            print(f'{metric} means_ms={[round(v*1000,4) for v in y]} intercept_ms={intercept*1000:.4f} slope_ns_per_iteration={slope*1e9:.2f} R2={r2:.6f}')
        diffs=[r['wall']-r['kernel'] for r in rows if r['arm']==a and r['count']==1]
        print(f'minimum median wall-minus-kernel ms={statistics.median(diffs)*1000:.4f}')

if __name__=='__main__':
    p=argparse.ArgumentParser(); g=p.add_mutually_exclusive_group(required=True); g.add_argument('--measure'); g.add_argument('--analyze'); a=p.parse_args(); measure(a.measure) if a.measure else analyze(a.analyze)
