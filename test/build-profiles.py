"""AI-authored CLI integration checks. Run make test-build-profiles."""
import os
from pathlib import Path
import platform
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / 'build/bender'
DIRECT = platform.system() in ('Linux', 'Darwin') and platform.machine().lower() in ('arm64', 'aarch64')
APPLE_ARM = platform.system() == 'Darwin' and DIRECT


def production_variants(name):
    """Exercise both selectors on the same fixtures. AI-authored by OpenAI GPT-6.3 Astra."""
    for backend in (('c', 'direct') if DIRECT else ('c',)):
        yield f'{name}-{backend}', ['--production', '--backend', backend]


def check_settings(source):
    # A shared pass request says nothing about which code will run. The
    # linked tests below check actual specializations and deoptimization.
    # AI-authored by OpenAI GPT-6.3 Astra.
    def settings(*flags, overrides=None):
        cmd = [CLI, '--no-jit', ROOT / 'test/build-profile-settings.ben', source, *flags]
        data = subprocess.check_output(cmd, cwd=work, text=True, timeout=20,
                                       env={**env, **(overrides or {})})
        return dict(line.split('=', 1) for line in data.splitlines())

    captured = 'STATE_U32 STATE_LITERALS STATE_CALL STATE_CHAIN STATE_REPEAT STATE_CARRY STATE_COUNTERS STATE_FIRST_MATCH'.split()
    private = ['PRIVATE_COUNTDOWN', 'PRIVATE_DOUBLE', 'PRIVATE_UNROLL', 'PRIVATE_SQUARES', 'PRIVATE_PAIRS',
               'BYTE_SPANS', 'MOVE_CYCLES', 'ORDERED_FOLDS', 'SLICE_BATCH']
    apple = ('FOLD_DIFFERENCES FOLD_ROWS I32_EXACT I32_ENTRY I32_FORWARD I32_RETAIN I32_BOUNDS '
             'I32_PACKED_BANKS I32_ROTATION_TRACES I32_LOOKAHEAD CLOSED_IMAGE DELAY_FRAMEWORKS').split()
    passes = ('TVEC_BOUNDS NEST DIRECT STATE UNBOXED RECURSIVE SCALAR SPEC '
              'GUARDED_CALLS CALL_ABI TABLE_HIT I32_WRITERS GLOBAL_ARRAYS SLICE_HIT').split() + captured + private
    defaults = {'BENDER_WPO_' + name: '1' for name in passes}
    requests = {'BENDER_WPO_' + name: '1' for name in apple}
    if APPLE_ARM:
        defaults.update(requests)
    defaults.update(BENDER_WPO_BUDGET='256', BENDER_WPO_PGO='1')
    changes = {key: '0' for key in defaults if key not in ('BENDER_WPO_BUDGET', 'BENDER_WPO_PGO')}
    if not APPLE_ARM:
        changes.update(requests)
    changes.update(BENDER_WPO_BUDGET='31', BENDER_WPO_NONNEGATIVE_RANGES='1',
                   BENDER_WPO_FOLD_PAIRS='1', BENDER_WPO_ARRAY_PAIRS='1',
                   BENDER_WPO_RECURSIVE_I32='1', BENDER_WPO_BYTE_STRIDES='1',
                   BENDER_WPO_HELPER_U32='1',
                   BENDER_WPO_UNSIGNED_REM='1', BENDER_WPO_I32_REVERSE_RUNS='1',
                   BENDER_NATIVE_SYMBOL_IDENTITY='1')
    for name, flags in production_variants('settings'):
        expected = dict(defaults, BENDER_WPO_AOT_MACHINE_ARM64='0')
        if name.endswith('-direct'):
            expected.update(BENDER_WPO_AOT_DIRECT='1', BENDER_WPO_AOT_MACHINE_ARM64='1',
                            BENDER_WPO_AOT_MACHINE='1', BENDER_WPO_AOT_RECOVERY='1',
                            BENDER_WPO_MACHINE_CAPTURES='1')
        assert settings(*flags) == dict(expected, ranking='true', shared='false')
        assert settings(*flags, '--no-pgo', overrides=changes) == {
            **expected, **changes, 'ranking': 'false', 'shared': 'false'}
        if platform.system() in ('Linux', 'Darwin'):
            assert settings(*flags, '--shared-pgo') == dict(expected, ranking='true', shared='true')
    disabled = settings('--production', '--backend', 'c', '--no-wpo',
                        overrides={**changes, **requests, 'BENDER_WPO_STATE_CARRY': '1'})
    assert all(disabled[k] == '0' for k in requests)
    assert disabled['BENDER_WPO_NONNEGATIVE_RANGES'] == disabled['BENDER_WPO_UNSIGNED_REM'] == '0'
    assert disabled['BENDER_WPO_STATE_U32'] == disabled['BENDER_WPO_STATE_LITERALS'] == '0'
    assert disabled['BENDER_WPO_STATE_CALL'] == disabled['BENDER_WPO_I32_RETAIN'] == '0'
    assert disabled['BENDER_WPO_FOLD_DIFFERENCES'] == disabled['BENDER_WPO_FOLD_PAIRS'] == '0'
    assert disabled['BENDER_WPO_FOLD_ROWS'] == '0'
    assert disabled['BENDER_WPO_ARRAY_PAIRS'] == '0'
    assert disabled['BENDER_WPO_RECURSIVE_I32'] == '0'
    assert disabled['BENDER_WPO_BYTE_STRIDES'] == '0'
    assert disabled['BENDER_WPO_HELPER_U32'] == '0'
    assert disabled['BENDER_WPO_I32_PACKED_BANKS'] == '0'
    assert disabled['BENDER_WPO_I32_REVERSE_RUNS'] == '0'
    assert disabled['BENDER_WPO_I32_ROTATION_TRACES'] == '0'
    assert disabled['BENDER_WPO_I32_LOOKAHEAD'] == '0'
    assert disabled['BENDER_WPO_STATE_CHAIN'] == disabled['BENDER_WPO_STATE_REPEAT'] == '0'
    assert disabled['BENDER_WPO_STATE_CARRY'] == '0'
    promoted = {'BENDER_WPO_' + k: '1' for k in ['GLOBAL_ARRAYS', 'SLICE_HIT', *captured, *private]}
    for args in [('--dev',), ('--release',), ('--production', '--no-native'),
                 ('--production', '--no-wpo')]:
        actual = settings(*args, overrides=promoted)
        assert all(actual[k] == '0' for k in promoted), (args, actual)
    release = settings('--release', '--wpo')
    explicit = settings('--release', '--wpo', overrides={**promoted, **requests})
    assert all(k not in release and explicit[k] == '1' for k in requests)
    assert all(release[k] == '0' and explicit[k] == '1' for k in promoted)


def check_specializations():
    # Test the public driver, including the parent table gate. Keep each
    # opt-out independent of the other pass. AI-authored by OpenAI GPT-6.3 Astra.
    for case, key, marker in [('revcomp', 'GLOBAL_ARRAYS', '/* proven byte source */'),
                              ('k-nucleotide', 'SLICE_HIT', '/* WPO borrowed slice */')]:
        game = ROOT / 'bench/benchmarksgame'
        source = game / (case + '.ben')
        data = (game / 'expected/input.1000.fa').read_bytes()
        expected = (game / 'expected' / (case.replace('-', '') + '.1000.out')).read_bytes()
        other = 'SLICE_HIT' if key == 'GLOBAL_ARRAYS' else 'GLOBAL_ARRAYS'
        cases = [(n, f, {}, True) for n, f in production_variants(case)]
        cases.extend([(case + '-off', ['--production'], {key: '0'}, False),
                      (case + '-independent', ['--production'], {other: '0'}, True),
                      (case + '-release', ['--release', '--wpo'], {}, False)])
        if key == 'SLICE_HIT':
            cases.append((case + '-no-table', ['--production'], {'TABLE_HIT': '0'}, False))
            cases.append((case + '-short', ['--production'], {'SLICE_BATCH': '0'}, True))
        else:
            cases.append((case + '-scalar', ['--production'], {'BYTE_SPANS': '0'}, True))
        for name, flags, overrides, enabled in cases:
            exe = work / name
            opts = {'BENDER_WPO_' + k: v for k, v in overrides.items()}
            subprocess.run([CLI, 'build', source, *flags, '--no-pgo', '--no-jit',
                            '--no-incremental', '-o', exe], env={**env, **opts}, cwd=work,
                           check=True, timeout=120, stdout=subprocess.DEVNULL)
            code = (work / (name + '-native/native.c')).read_text()
            assert (marker in code) == enabled, name
            if key == 'GLOBAL_ARRAYS':
                assert code.count('Leave one proven iteration') == (2 if enabled and 'BYTE_SPANS' not in overrides else 0), name
            else:
                assert ('3 * nxmore_' in code) == (enabled and 'SLICE_BATCH' not in overrides), name
            for extra in ({}, {'BENDER_NATIVE_FORCE_DEOPT': '1'}):
                assert subprocess.check_output([exe], input=data, cwd=work, timeout=30,
                                               env={**env, **extra}) == expected, (name, extra)


def check_ordered_rows():
    """Check default selection, opt-outs and suspended state. AI-authored by OpenAI GPT-6.3 Astra."""
    if not APPLE_ARM:
        return
    source = ROOT / 'test/fixtures/wpo-fold-differences.ben'
    expected = subprocess.check_output([CLI, '--no-jit', source], cwd=work, timeout=60,
                                       env={**env, 'BENDER_NATIVE_EXECUTORS': '0'})
    cases = [(name, flags, {}, (2, 2)) for name, flags in production_variants('rows')]
    cases.extend([('ordered-only', ['--production'], {'BENDER_WPO_FOLD_DIFFERENCES': '0'}, (0, 0)),
                  ('one-row', ['--production'], {'BENDER_WPO_FOLD_ROWS': '0'}, (2, 0)),
                  ('no-fold', ['--production'], {'BENDER_WPO_ORDERED_FOLDS': '0'}, (0, 0))])
    for name, flags, overrides, counts in cases:
        exe = work / name
        subprocess.run([CLI, 'build', source, *flags, '--no-pgo', '--no-jit', '--no-incremental', '-o', exe],
                       cwd=work, env={**env, **overrides}, check=True, timeout=120, stdout=subprocess.DEVNULL)
        code = (work / (name + '-native/native.c')).read_text()
        assert (code.count('Exact polynomial differences,'), code.count('Independent ordered rows:')) == counts, name
        assert 'Paired polynomial products' not in code
        assert subprocess.check_output([exe], cwd=work, timeout=60, env=env) == expected, name


def check_captured_calls():
    """Inspect each tier and replay its misses. AI-authored by OpenAI GPT-6.3 Astra."""
    game = ROOT / 'bench/benchmarksgame'
    source = game / 'fasta.ben'
    expected = (game / 'expected/fasta.1000.out').read_bytes()
    markers = ('wpos_positive_u32', 'wpos_u32_4 % 139968u', 'nx_state_call_',
               'nx_state_chain_', 'next = nx_state_repeat_')
    cases = [(name, flags, {}, '11111') for name, flags in production_variants('captured')]
    for name, bits in [('STATE', '00000'), ('STATE_U32', '00000'), ('STATE_LITERALS', '10111'),
                       ('UNBOXED', '11000'), ('STATE_CALL', '11000'), ('STATE_CHAIN', '11100'),
                       ('STATE_REPEAT', '11110')]:
        cases.append((name, ['--production'], {'BENDER_WPO_' + name: '0'}, bits))
    cases.append(('captured-release', ['--release', '--wpo'], {}, '00000'))
    for name, flags in production_variants('boxed'):
        cases.append((name, flags, {'BENDER_WPO_STATE_CARRY': '0'}, '11111'))
    cases.append(('no-repeat', ['--production'], {'BENDER_WPO_STATE_CARRY': '1',
                                                 'BENDER_WPO_STATE_REPEAT': '0'}, '11110'))
    cases.append(('no-counters', ['--production'], {'BENDER_WPO_STATE_COUNTERS': '0'}, '11111'))
    cases.append(('no-mask', ['--production'], {'BENDER_WPO_STATE_FIRST_MATCH': '0'}, '11111'))
    for name, flags, switches, bits in cases:
        exe = work / name
        subprocess.run([CLI, 'build', source, *flags, '--no-pgo', '--no-jit',
                        '--no-incremental', '-o', exe], env={**env, **switches}, cwd=work,
                       check=True, timeout=120, stdout=subprocess.DEVNULL)
        code = (work / (name + '-native/native.c')).read_text()
        actual = ''.join('1' if marker in code else '0' for marker in markers)
        assert actual == bits, (name, actual, bits)
        assert ('nx_chain_consume_' in code) == (bits.endswith('1') and not name.startswith('boxed-')), name
        assert ('++counter_4;' in code) == ('nx_chain_consume_' in code and name != 'no-counters'), name
        assert ('if (short_search) {' in code) == ('nx_chain_consume_' in code and name != 'no-mask'), name
        assert 'nx_repeat_number(ctx.input->data[i])' not in code
        for extra in ({}, {'BENDER_NATIVE_FORCE_DEOPT': '1'}):
            assert subprocess.check_output([exe, '1000'], cwd=work, timeout=30,
                                           env={**env, **extra}) == expected, (name, extra)


def check_private_loops():
    """Inspect each production selector and independent opt-outs. AI-authored by OpenAI GPT-6.3 Astra."""
    game = ROOT / 'bench/benchmarksgame'
    expected = (game / 'expected/mandelbrot.200.out').read_bytes()
    cases = [(name, flags, True, True) for name, flags in production_variants('loops')]
    for count, double in [(False, True), (True, False), (False, False)]:
        cases.append((f'loops-{int(count)}-{int(double)}', ['--production'], count, double))
    for name, flags, count, double in cases:
        exe = work / name
        options = {f'BENDER_WPO_PRIVATE_{k}': '0' for k, enabled in
                   [('COUNTDOWN', count), ('DOUBLE', double)] if not enabled}
        subprocess.run([CLI, 'build', game / 'mandelbrot.ben', *flags, '--no-pgo', '--no-jit',
                        '--no-incremental', '-o', exe], env={**env, **options}, cwd=work,
                       check=True, timeout=120, stdout=subprocess.DEVNULL)
        code = (work / (name + '-native/native.c')).read_text()
        assert ('--remaining_;' in code) == count and ('vd8_ + vd8_;' in code) == double, name
        assert ('Independent countdown pair' in code) == count, name
        for force in ('0', '1'):
            assert subprocess.check_output([exe, '200'], cwd=work, timeout=30,
                                           env={**env, 'BENDER_NATIVE_FORCE_DEOPT': force}) == expected


def run(*args, reject=False):
    result = subprocess.run(args, cwd=work, env=env, capture_output=True, text=True,
                            stdin=subprocess.DEVNULL, timeout=120)
    if result.returncode != (2 if reject else 0):
        raise RuntimeError(f'{args}: {result.returncode}: {result.stderr}')
    return result.stdout


with tempfile.TemporaryDirectory(dir=ROOT / 'build') as tmp:
    work = Path(tmp)
    (work / 'build').mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(('BENDER_', 'JANET_'))}
    env.update(XDG_CACHE_HOME=str(work / 'cache'), BENDER_NO_PROFILE='1')
    source = work / 'a test.ben'
    source.write_text('(spit "executed" "yes")\n(print (+ 40 2))\n')
    marker = work / 'executed'
    assert 'build FILE.ben' in run(CLI, '--help')
    assert '--backend c|direct' in run(CLI, 'build', '--help')
    check_settings(source)
    check_ordered_rows()
    check_specializations()
    check_captured_calls()
    check_private_loops()
    for flags in [[], ['--dev', '--production'], ['--release', '--dev'], ['--unknown'],
                  ['--no-native', '--wpo'], ['--wpo', '--no-wpo'], ['-o'], ['-o', source],
                  ['--backend'], ['--backend', 'unavailable'], ['--backend', 'c', '--backend', 'direct'],
                  ['--backend', 'c', '--dev'], ['--backend', 'direct', '--no-native'],
                  ['--shared-pgo'], ['--shared-pgo', '--dev', '--no-pgo'],
                  ['--shared-pgo', '--production', '--no-wpo'], ['--shared-pgo', '--object'],
                  ['--backend', 'direct', '--no-wpo'], ['--backend', 'c', '--object']]:
        run(CLI, 'build', *([source] if flags else []), *flags, reject=True)
    for flags in [[], ['--no-jit']]:
        assert run(CLI, *flags, source).strip() == '42'
        marker.unlink()
    run(CLI, 'build', source)
    assert run(source.with_suffix('')).strip() == '42'
    marker.unlink()
    run(CLI, '--aot', source, '--no-jit', '-o', 'legacy')
    assert run(work / 'legacy').strip() == '42'
    marker.unlink()
    for name, flags, native in [
        ('default', [], True), ('release', ['--release', '--no-jit'], True),
        ('dev', ['--dev'], False), ('vm', ['--production', '--no-native', '--no-jit'], False),
        ('prod', ['--production'], True), ('off', ['--production', '--no-wpo', '--no-pgo'], True),
        ('explicit-c', ['--backend', 'c', '--no-jit'], True),
    ]:
        exe = work / name
        run(CLI, 'build', source, *flags, '-o', exe)
        assert not marker.exists(), 'build executed user code'
        assert (work / (name + '-native/native.c')).exists() == native
        assert run(exe).strip() == '42'
        marker.unlink()
    # A rejected call has no fiber to drive. Check normal process exit in
    # both VM-only and native images. AI-authored by OpenAI GPT-6.3 Astra.
    entry = work / 'entry.ben'
    entry.write_text('(defn main [arg] (print arg))\n')
    # -E terminates the compiler options. The program owns all later arguments.
    assert '--help' in run(CLI, '--aot', entry, '--no-jit', '-E', '--help').splitlines()
    for flag in ('--dev', '--release', '--production'):
        exe = work / ('entry' + flag)
        run(CLI, 'build', entry, flag, '--no-jit', '-o', exe)
        assert run(exe, 'ok') == 'ok\n'
        for argv in ([], ['one', 'two']):
            failed = subprocess.run([exe, *argv], cwd=work, env=env, capture_output=True,
                                    text=True, timeout=10)
            assert failed.returncode == 1 and not failed.stdout, failed
            assert f'arity mismatch in main, got {len(argv)}' in failed.stderr, failed
    # A known eligible body checks actual emitted code, including the opt-out.
    fixture = ROOT / 'test/suite-wpo-bounds.ben'
    for name, flags, guards in [*((n, f, True) for n, f in production_variants('bounds')),
                                ('release-wpo', ['--release', '--wpo'], True),
                                ('release-default', ['--release'], False),
                                ('control', ['--production', '--no-wpo'], False)]:
        run(CLI, 'build', *flags, fixture, '-o', name)
        code = (work / (name + '-native/native.c')).read_text()
        assert ('tvec bounds' in code) == guards
        assert run(work / name) == run(CLI, '--no-jit', fixture)
    # Production inlines guarded table hits independently of bucket reuse.
    # AI-authored by OpenAI GPT-6.3 Astra.
    table = ROOT / 'test/suite-wpo-table-hit.ben'
    reference = run(CLI, '--no-jit', table)
    for name, flags, switch, enabled in [
            *((n, f, None, True) for n, f in production_variants('table-prod')),
            ('table-off', ['--production'], '0', False),
            ('table-wpo', ['--wpo'], None, False),
            ('table-disabled', ['--production', '--no-wpo'], '1', False)]:
        if switch is not None:
            env['BENDER_WPO_TABLE_HIT'] = switch
        run(CLI, 'build', table, *flags, '--no-pgo', '--no-jit', '-o', name)
        env.pop('BENDER_WPO_TABLE_HIT', None)
        code = (work / (name + '-native/native.c')).read_text()
        assert ('/* WPO table hit region */' in code) == enabled, name
        assert 'if (bender_native_table_get_reuse(' not in code, name
        assert run(work / name) == reference
        env['BENDER_NATIVE_FORCE_DEOPT'] = '1'
        assert run(work / name) == reference
        del env['BENDER_NATIVE_FORCE_DEOPT']
    # Compare every visible array element after successful writes, late
    # refusal and forced VM recovery. AI-authored by OpenAI GPT-6.3 Astra.
    # The direct executor test forces compilation of straight-line callers.
    # Give those same helpers loop callers eligible under ordinary profiles.
    source_text = (ROOT / 'test/fixtures/wpo-i32-full-write.ben').read_text()
    for helper in ('copy-and-adjust', 'copy-suffix-and-adjust', 'reverse-prefix'):
        call = f'({helper} dst src)'
        original = f'(def result {call})'
        assert source_text.count(original) == 1
        source_text = source_text.replace(original, f'(var result nil)\n  (for i 0 1 (set result {call}))')
    writer = work / 'fill-loops.ben'
    writer.write_text(source_text)
    for name, flags, switch, enabled in [
            *((n, f, None, True) for n, f in production_variants('fill')),
            ('fill-off', ['--production'], '0', False),
            ('fill-wpo', ['--wpo'], None, False),
            ('fill-disabled', ['--production', '--no-wpo'], '1', False)]:
        if switch is not None:
            env['BENDER_WPO_I32_WRITERS'] = switch
        run(CLI, 'build', writer, *flags, '--no-pgo', '--no-jit', '-o', name)
        env.pop('BENDER_WPO_I32_WRITERS', None)
        code = (work / (name + '-native/native.c')).read_text()
        for marker in ('i32 full overwrite', 'nonallocating i32 entry', 'exact i32 FP status'):
            assert code.count('/* WPO ' + marker + ' */') == (2 if enabled else 0), (name, marker)
        if enabled:
            for case in ('zero', 'one', '128', '129', 'alias', 'late-invalid', 'post-loop-overflow',
                         'gc', 'signed-bounds', 'suffix', 'reverse', 'upper-oob'):
                oracle = run(CLI, '--no-jit', writer, case)
                assert oracle and run(work / name, case) == oracle, case
                env['BENDER_NATIVE_FORCE_DEOPT'] = '1'
                assert run(work / name, case) == oracle, case
                del env['BENDER_NATIVE_FORCE_DEOPT']
    if platform.machine().lower() in ('arm64', 'aarch64'):
        # Exercise Stage 1's public profile without setting internal pass flags.
        tak = ROOT / 'bench/stalin/ports/tak-family.ben'
        for mode in ('no-wpo', 'wpo'):
            name = 'tak-' + mode
            run(CLI, 'build', tak, '--' + mode, '--no-jit', '-o', name)
            code = (work / (name + '-native/native.c')).read_text()
            assert any('generated native-recursion executor' in line and '(tak);' in line
                       for line in code.splitlines())
            assert 'WPO recursive numeric self-call' not in code
            assert run(work / name, 'tak') == '7\n' * 1000
    print('build profiles: VM, automatic JIT policy, native, WPO and fallback passed')
