"""AI-authored untimed toolchain harness for checked-in local Game source ports."""
from pathlib import Path
import shutil

from qualification_runtime import check_output, run

HERE = Path(__file__).resolve().parent


def port_commands(case, work, env):
    """Build C/Rust and return source launch commands without timing wrappers."""
    names = {'C':('CC','cc'), 'Rust':('RUSTC','rustc'), 'Julia':('JULIA','julia'), 'SBCL':('SBCL','sbcl')}
    tools = {}
    for arm,(key,default) in names.items():
        exe = shutil.which(env.get(key,default),path=env.get('PATH'))
        if exe is None:
            raise ValueError(f'optional all-port check requires {arm} ({key})')
        tools[arm] = Path(exe).absolute()
    arms = {}
    # subprocess does not inherit make's jobserver descriptors.
    build_env = {key:value for key,value in env.items()
                 if key not in ('MAKEFLAGS','MFLAGS','CARGO_MAKEFLAGS')}
    for arm, ext, flags in (('C','c',['-std=c11','-O2']),('Rust','rs',['-C','opt-level=3'])):
        executable = work/f'{case}-{ext}'
        root = HERE/'ports'/arm.lower()
        result = run([tools[arm],*flags,root/f'{case}.{ext}','-o',executable],
                     work,build_env,timeout=120)
        check_output(result,b'',f'build {case} {arm}')
        if not executable.is_file():
            raise ValueError(f'{case} {arm}: compiler emitted no executable')
        arms[arm] = [executable]
    (work/'depot').mkdir()
    env.update(JULIA_DEPOT_PATH=str(work/'depot'), JULIA_LOAD_PATH='@stdlib', JULIA_NUM_THREADS='1')
    arms['Julia'] = [tools['Julia'],'--startup-file=no','-t','1',HERE/'ports/julia'/f'{case}.jl']
    for arm in ('sbcl','sbcl-best'):
        # Load the checked-in source, then invoke its unmodified entry. No clock harness.
        arms[arm] = [tools['SBCL'],'--noinform','--no-sysinit','--no-userinit','--non-interactive',
                     '--load',HERE/arm/f'{case}.lisp']
    return arms


def with_argument(arm, command, n=None):
    if n is not None and (type(n) is not int or n < 0):
        raise ValueError('expected a nonnegative integer benchmark argument')
    if arm in ('sbcl','sbcl-best'):
        entry = '(game-main)' if n is None else f'(game-main {n})'
        return [*command,'--eval',entry]
    return [*command,str(n)] if n is not None else command
