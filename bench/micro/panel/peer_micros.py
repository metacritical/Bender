"""AI-authored adapter for independently checked native peer micro rows."""
import math
import os
from pathlib import Path

import analyze
import langs
import measure
import ruby_native


def prepare(ctx, name):
    tool = ruby_native.tool_setup(ctx, name)
    _, version_command, env, suffix, _ = tool
    _, libdir = ctx.blas
    library = 'libopenblas.dylib' if langs.DARWIN else 'libopenblas.so'
    env['BENCH_OPENBLAS'] = os.environ.get('BENCH_OPENBLAS', str(Path(libdir) / library))
    cwd = Path(ctx.build) / name
    cwd.mkdir(parents=True, exist_ok=True)
    probe = ruby_native.capture(version_command, env, cwd, 30)
    if probe['rc'] != 0 or not probe['stdout'].strip():
        raise langs.BuildError(f'version/mode probe rejected (rc={probe["rc"]})')
    folder = 'ruby' if suffix == 'rb' else 'clojurenative'
    source = Path(ctx.up) / folder / f'perf.{suffix}'
    command, build = ruby_native.peer_program(tool, source, cwd)
    if build and not build['ok']:
        raise langs.BuildError(f'AOT build rejected (rc={build["rc"]}); see {build["log"]}')
    return command, env, probe['stdout'].strip(), build


def run(ctx, name, command, env, spin_bin, failures):
    rows, rss, wall = {}, [], 0.0
    for row in analyze.ROWS:
        if row in failures:
            continue
        args = [*command, row, '1' if ctx.smoke else '5']
        result = measure.run_once(args, env, spin_bin, cwd=Path(ctx.build) / name,
                                  timeout=ctx.peer_timeout)
        parsed = measure.parse_rows(result['stdout'])
        ms = parsed.get(row, 0)
        if result['rc'] != 0 or set(parsed) != {row} or not math.isfinite(ms) or ms <= 0:
            failures[row] = {k: result[k] for k in ('rc', 'stderr_tail', 'stdout')}
        else:
            rows[row] = ms
        rss.append(result['rss_bytes'])
        wall += result['wall_s']
    return {'rc': 0, 'rows': rows, 'rss_bytes': max(rss, default=0),
            'wall_s': wall, 'stderr_tail': ''}
