#!/usr/bin/env python3
"""AI-authored machine-local Spectralnorm orchestrator. By default no timing.

Uses the frozen runner without modifying it. Accepted results require a
complete report, a passing independent audit and matching SBCL identity checks.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

TOOLS = Path(__file__).resolve().parent
RUNNER = Path('/private/tmp/spectralnorm-clbg5500.I2xroz/panel.py')
PROGRAMS = {
    RUNNER: '1b66061beac8f08b099c422f93e7d2b8914a859c2cc57b21d4ee488b4740f7e2',
    TOOLS/'verify-sbcl-launch-chain.py': 'f7dcdca13f9d22b2b6fa58d2fa4c50ec4926e2cc1539ba84101d578816b1b38c',
    TOOLS/'verify-spectralnorm-panel.py': 'ec93e6e0a1de08153e093055d1bbb9644e1a065ed5355a49afe87e7c1d8b9330',
}


def need(ok, why):
    if not ok:
        raise ValueError(why)


def invoke(path, *args, capture=False):
    return subprocess.run([sys.executable, '-I', str(path), *map(str, args)],
                          stdin=subprocess.DEVNULL, capture_output=capture, check=False)


def stable_tools():
    for p, h in PROGRAMS.items():
        with p.open('rb') as f:
            need(hashlib.file_digest(f, 'sha256').hexdigest() == h, f'program drift: {p}')


def chain():
    result = invoke(TOOLS/'verify-sbcl-launch-chain.py', capture=True)
    need(result.returncode == 0, f'SBCL launch chain rejected: {result.stderr.decode(errors="replace").strip()}')
    data = json.loads(result.stdout)
    need(data['scope'] == 'current local file identity only' and len(data['files']) == 5, 'invalid launch-chain receipt')
    return result.stdout


def write_once(path, raw):
    with path.open('xb') as f:
        f.write(raw)


def orchestrate(out, full):
    # The parent is created before calling anything, so the runner never
    # overwrites old evidence and the pre receipt survives runner failure.
    out.mkdir(mode=0o700)
    result = dict(status='incomplete', authorship='AI-authored', mode='full' if full else 'preflight',
                  panel='panel/manifest.json')
    try:
        stable_tools()
        before = chain()
        write_once(out/'sbcl-chain-before.json', before)
        flags = () if full else ('--preflight-only',)
        child = invoke(RUNNER, out/'panel', *flags)
        stable_tools()
        after = chain()
        write_once(out/'sbcl-chain-after.json', after)
        need(before == after, 'launch chain changed during the invocation')
        need(child.returncode == 0, f'frozen runner exit {child.returncode}')
        manifest = out/'panel/manifest.json'
        raw = manifest.read_bytes()
        data = json.loads(raw)
        state = data['status']
        result.update(runner_status=state, manifest_sha256=hashlib.sha256(raw).hexdigest())
        if not full:
            need(data['blocks'] == [] and 'wall_comparisons' not in data,
                 'preflight unexpectedly contains timing blocks')
            need(state in ('preflight only', 'withheld by quiet preflight'), 'unexpected preflight outcome')
            result['status'] = 'eligible preflight, no timing' if state == 'preflight only' else 'withheld'
        elif state == 'complete guarded pilot':
            checked = invoke(TOOLS/'verify-spectralnorm-panel.py', manifest)
            need(checked.returncode == 0 and manifest.read_bytes() == raw, 'complete panel audit or stability check failed')
            result['status'] = 'verified complete pilot'
        elif state in ('withheld by quiet preflight', 'withheld: incomplete panel'):
            need('wall_comparisons' not in data, 'veto contains comparisons')
            if state == 'withheld by quiet preflight':
                need(data['blocks'] == [], 'preflight veto contains blocks')
            result['status'] = 'withheld'
        else:
            raise ValueError(f'not a terminal runner state: {state}')
    except (OSError, ValueError, TypeError, KeyError) as error:
        result['reason'] = str(error)
    write_once(out/'session.json', (json.dumps(result,indent=2)+'\n').encode())
    print(result['status'], result.get('reason', ''))
    return {'verified complete pilot': 0,'eligible preflight, no timing': 0,'withheld': 2}.get(result['status'],1)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('output', type=Path, help='new directory; must not already exist')
    cli.add_argument('--run-panel', action='store_true')
    args = cli.parse_args()
    try:
        # Resolve only the parent; an existing leaf symlink is never followed.
        out = args.output.parent.resolve(strict=True)/args.output.name
        return orchestrate(out, args.run_panel)
    except OSError as error:
        print(f'cannot create timing receipt: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
