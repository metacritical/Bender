#!/usr/bin/env python3
"""AI-authored byte oracle and untimed checks for local Game reverse complement."""
from hashlib import sha256
import os
from pathlib import Path
import shutil
import sys

from game_fasta_reference import checked_digest, render

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import build_image, check_output, regression_cli, run

UPPER = b'ABCDGHKMNRSTUVWY'
ALPHABET = UPPER + UPPER.lower()
COMPLEMENT = b'TVGHCDMKNYSAABWR'
TABLE = bytes.maketrans(ALPHABET, COMPLEMENT*2)
ELEMENTS = dict(zip(UPPER, COMPLEMENT))
LENGTHS = (0,1,59,60,61,119,120,121,300)
EDGES = (
    (b'>one\nAC\n>empty', b'>one\nGT\n>empty', b'>one\nGT\n>empty\n', b'>one\nGT\n>empty\n'),
    (b'AA\n>one\nAC\n', b'>one\nGTTT\n', b'>one\nGTTT\n', b'>one\nGT\n'),
    (b'>one\nA>C\n', b'>one\nT\n>C\n', b'>one\nG>T\n', b'>one\nG>T\n'),
)


def reference(raw):
    if not raw.startswith(b'>') or not raw.endswith(b'\n') or not raw.isascii() or b'\r' in raw:
        raise ValueError('outside the ASCII LF FASTA contract')
    records = []
    for line in raw[:-1].split(b'\n'):
        if line.startswith(b'>'):
            if any(c < 32 or c > 126 for c in line):
                raise ValueError('nonprintable FASTA header')
            records.append((line,bytearray()))
        elif any(c not in ALPHABET for c in line):
            raise ValueError('unsupported FASTA sequence byte')
        else:
            records[-1][1].extend(line)
    output, lengths = [], []
    for header,seq in records:
        lengths.append(len(seq))
        values = seq[::-1].translate(TABLE)
        if values != bytes(ELEMENTS[c] for c in reversed(seq.upper())):
            raise ValueError('FASTA transform implementations disagree')
        output.append(header+b'\n')
        output.extend(values[i:i+60]+b'\n' for i in range(0,len(values),60))
    return b''.join(output), tuple(lengths)


def fixture():
    out = []
    for index,size in enumerate(LENGTHS):
        s = (ALPHABET * ((size+len(ALPHABET)-1)//len(ALPHABET)))[:size]
        out.append(f'>record {index} mixed CASE  '.encode())
        pos = 0
        while pos < size:
            span = 1 + (pos*13+index*7)%26
            out.append(s[pos:pos+span])
            pos += span
    return b'\n'.join(out)+b'\n'


def comparators(work, env):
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
        executable = work/f'revcomp-{ext}'
        root = HERE/'ports'/arm.lower()
        check_output(run([tools[arm],*flags,root/f'revcomp.{ext}','-o',executable],work,build_env),b'',f'build {arm}')
        arms[arm] = ([executable],0)
    (work/'depot').mkdir()
    env.update(JULIA_DEPOT_PATH=str(work/'depot'), JULIA_LOAD_PATH='@stdlib', JULIA_NUM_THREADS='1')
    arms['Julia'] = ([tools['Julia'],'--startup-file=no','-t','1',HERE/'ports/julia/revcomp.jl'],1)
    for arm in ('sbcl','sbcl-best'):
        # Load the checked-in source, then invoke its unmodified entry. No clock harness.
        arms[arm] = ([tools['SBCL'],'--noinform','--no-sysinit','--no-userinit','--non-interactive',
                      '--load',HERE/arm/'revcomp.lisp','--eval','(game-main)'],2)
    return arms


def check(bender, native, work, env):
    all_ports = os.environ.get('REVCOMP_PORTS','0')
    if all_ports not in ('0','1'):
        raise ValueError('REVCOMP_PORTS must be 0 or 1')
    source, image = HERE/'revcomp.ben', work/'revcomp.img'
    build_image(bender,source,image,work,env,native)
    arms = {'VM':([bender,'--no-jit',source],0), 'AOT':([image],0)}
    if all_ports == '1':
        arms.update(comparators(work,env))
    small = (HERE/'expected/input.1000.fa').read_bytes()
    large = render(400000)
    checked_digest(400000,large)
    for label, raw, sizes in (('mixed-case',fixture(),LENGTHS),('small',small,(2000,3000,5000)),
                              ('perf',large,(800000,1200000,2000000))):
        expected, lengths = reference(raw)
        if lengths != sizes or reference(expected)[1] != sizes:
            raise ValueError(f'{label}: record sizes changed')
        if label == 'small' and expected != (HERE/'expected/revcomp.1000.out').read_bytes():
            raise ValueError('canonical small oracle mismatch')
        if label == 'perf' and (len(expected) != 4066745 or sha256(expected).hexdigest() !=
                (HERE/'expected/perf/revcomp.400000.sha256').read_text().strip()):
            raise ValueError('canonical perf oracle mismatch')
        for arm,(argv,_) in arms.items():
            check_output(run(argv,work,env,input_bytes=raw),expected,f'{label} {arm}')
    for i,(raw,*expected) in enumerate(EDGES):
        try:
            reference(raw)
        except ValueError:
            pass
        else:
            raise ValueError('valid-input oracle accepted an out-of-contract fixture')
        for arm,(argv,parser_family) in arms.items():
            check_output(run(argv,work,env,input_bytes=raw),expected[parser_family],f'parser {i} {arm}')
    print(f'Game revcomp: {3*len(arms)} exact valid outputs and {len(EDGES)*len(arms)} separate parser controls')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
