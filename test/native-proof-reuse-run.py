#!/usr/bin/env python3
"""AI-authored Phase 5 runner. Reuses Phase 4 workload/validation, not its trials."""
import hashlib
import importlib.util
import json
import random
import sys
from pathlib import Path

spec = importlib.util.spec_from_file_location('residual', Path(__file__).with_name('native-call-residual-run.py'))
residual = importlib.util.module_from_spec(spec)
spec.loader.exec_module(residual)
clean_env = residual.clean_env


def invoke(binary, source, case, setting, stage, dest):
    def env():
        result = clean_env()
        result['BENDER_NATIVE_PRIVATE_PROOF_REUSE'] = str(setting)
        return result
    residual.clean_env = env
    stem = dest / f'{case}-{setting}'
    return invoke_at(binary, source, case, setting, stage, stem)


def invoke_at(binary, source, case, setting, stage, stem):
    # The Phase 4 runner sanitizes config before each child. Preserve this
    # single explicit override and record it even if the child fails.
    stem.parent.mkdir(parents=True, exist_ok=True)
    Path(f'{stem}.setting').write_text(f'{setting}\n')
    row = residual.invoke(binary, case, 'private', residual.REPS, source, stage, stem)
    if stage == 'attribution':
        packets = row['take']
        assert row['matches'] == row['verify'] == packets * (1 if setting else 15), row
    return row


def main(stage, artifact, dest):
    artifact, dest = Path(artifact).resolve(), Path(dest).resolve()
    dest.mkdir(exist_ok=False)
    if stage in ('preflight', 'attribution'):
        results = []
        binary = artifact/('timed' if stage == 'preflight' else 'attribution')
        for case in residual.CASES:
            off, on = [invoke(binary, artifact/'source.ben', case, i, stage, dest) for i in range(2)]
            assert all(off[key] == on[key] for key in off if key not in ('matches', 'verify'))
            results.append({'case':case, 'off':off, 'on':on})
        (dest/'records.json').write_text(json.dumps(results,indent=2)+'\n')
        return 0
    if stage != 'timed':
        raise SystemExit('usage: runner.py preflight|attribution BUILDDIR DEST or timed MANIFEST DEST')
    manifest = json.loads(artifact.read_text())
    for name, digest in manifest['files'].items():
        assert hashlib.sha256(Path(name).read_bytes()).hexdigest() == digest, name
    (dest/'manifest.json').write_bytes(artifact.read_bytes())
    records = []
    rng = random.Random(20261126)
    for case in residual.CASES:
        pairs = []
        record = {'case':case,'status':'pending','pairs':pairs}
        records.append(record)
        def child(setting, label):
            residual.clean_env = lambda: dict(clean_env(), BENDER_NATIVE_PRIVATE_PROOF_REUSE=str(setting))
            return invoke_at(manifest['binary'], manifest['source'], case, setting, stage,
                             dest/f'{case}-{label}-{setting}')
        try:
            for i in (0,1):
                child(i,'warm')
            for i in range(8):
                order = (0,1) if i%2==0 else (1,0)
                pairs.append({('private' if setting else 'public'): child(setting, f'{i:02d}')
                              for setting in order})
            # Preserve Phase 4 calculation exactly, relabel old public/private keys.
            summary = {k:residual.summarize(pairs,k,rng) for k in ('elapsed_ns','instructions','cycles')}
            for value in summary.values():
                if 'ratio' in value:
                    value['off_median'] = value.pop('public_median')
                    value['on_median'] = value.pop('private_median')
            record['summary'] = summary
            record['pairs'] = [{'off': pair['public'], 'on': pair['private']} for pair in pairs]
            record['status'] = 'complete'
        except Exception as exc:
            record.update(status='failed-no-comparison',error=str(exc))
            print(exc,file=sys.stderr)
        (dest/'records.json').write_text(json.dumps(records,indent=2)+'\n')
    return int(any(r['status']!='complete' for r in records))


if __name__ == '__main__':
    raise SystemExit(main(*sys.argv[1:]))
