"""AI-authored CLI integration checks. Run make test-build-profiles."""
import os
from pathlib import Path
import platform
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / 'build/bender'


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
    for name, flags, guards in [('bounds', ['--production'], True),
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
            ('table-prod', ['--production'], None, True),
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
            ('fill', ['--production'], None, True),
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
