"""AI-authored opt-in comparator commands for the normalized valid corpus only."""
from hashlib import sha256
from pathlib import Path
import shutil

from qualification_runtime import run

FIXTURES = Path(__file__).resolve().parent/'fixtures'
PINS = {
    'c':'c37730f8e9d5d2b76d4d395f1d162d61bee933475414f9b3134fb1b4ad874fd6',
    'rs':'218ea7ed334fefeb2013708f21614767d55ac27b6a8045badbb49839b77fc28f',
    'jl':'c78e97be8aeeb3403d958f6a3dd6356c49a0aeff5d720ae26a80780676ef956e',
    'lisp':'270d155480f5155a6fd7625b8b6a15399e638bed55506c4bb9bd9ea858b3ccc1',
}
TOOLS = {'C':('CC','cc'), 'Rust':('RUSTC','rustc'), 'Julia':('JULIA','julia'), 'SBCL':('SBCL','sbcl')}


def comparator_tools(env):
    commands = {name:env.get(key,default) for name,(key,default) in TOOLS.items()}
    found = {name:shutil.which(cmd,path=env.get('PATH')) for name,cmd in commands.items()}
    missing = [f'{name} ({commands[name]})' for name,path in found.items() if path is None]
    if missing:
        raise ValueError('requested hex warm comparator checks need: '+', '.join(missing))
    return {name:Path(path).absolute() for name,path in found.items()}


def comparators(work, env, tools, *, transform=None):
    files = {}
    for suffix,want in PINS.items():
        original = FIXTURES/f'hex-warm-batch.{suffix}'
        raw = original.read_bytes()
        if sha256(raw).hexdigest() != want:
            raise ValueError(f'normalized hex comparator driver drift: {original.name}')
        files[suffix] = original
        if transform is not None:
            files[suffix] = work/original.name
            files[suffix].write_bytes(transform(suffix,raw.decode('utf-8')).encode('utf-8'))
    # Historical C uses signed long and %x with uint32_t on the reviewed ABI.
    abi = work/'hex-c-abi.h'
    abi.write_text('#include <limits.h>\n#include <stdint.h>\n'
                   '_Static_assert(LONG_MAX >= INT64_MAX && UINT_MAX == UINT32_MAX, "requires wide long and uint32 unsigned int");\n'
                   '_Static_assert(_Generic((uint32_t)0, unsigned int: 1, default: 0), "requires uint32_t as unsigned int");\n',
                   encoding='ascii')
    c, rust = work/'hex-c', work/'hex-rust'
    for arm,argv,app in (
        ('C',[tools['C'],'-std=c11','-O2','-include',abi,files['c'],'-o',c],c),
        ('Rust',[tools['Rust'],'--crate-name','hex_warm_batch','--edition=2021','-C','opt-level=3',files['rs'],'-o',rust],rust),
    ):
        result = run(argv,work,env,timeout=120)
        if result.returncode or not app.is_file():
            raise ValueError(f'{arm} hex batch build failed: {result.stderr[-1200:]!r}')
    depot = work/'julia-depot'
    depot.mkdir()
    env.update(JULIA_DEPOT_PATH=str(depot),JULIA_LOAD_PATH='@stdlib',JULIA_NUM_THREADS='1')
    return {
        'C':[c], 'Rust':[rust],
        'Julia':[tools['Julia'],'--startup-file=no','--threads=1',files['jl']],
        'SBCL':[tools['SBCL'],'--noinform','--no-sysinit','--no-userinit','--disable-debugger',
                '--eval','(assert (>= most-positive-fixnum (expt 2 51)))', '--script',files['lisp']],
    }
