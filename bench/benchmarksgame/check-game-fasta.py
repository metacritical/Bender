#!/usr/bin/env python3
"""AI-authored FASTA test: independent numeric oracle, exact Bender outputs."""
import os
from pathlib import Path
import sys

from game_fasta_reference import (
    CHECK_SIZES, MOD, checked_digest, cycles, render, repeat, seed_after, write_verified_stdin,
)

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import build_image, check_output, regression_cli, run
from game_correctness_ports import port_commands, with_argument


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def check_nonoverwrite(work, data):
    path = work/'generated.fa'
    require(write_verified_stdin(path) == checked_digest(400000, data), 'wrong generated input hash')
    require(path.read_bytes() == data, 'published input differs from verified bytes')
    alias = work/'alias.fa'
    alias.symlink_to(path)
    for target in (path,alias):
        try:
            write_verified_stdin(target)
        except FileExistsError:
            pass
        else:
            raise ValueError(f'replaced existing FASTA path: {target.name}')
    require(alias.is_symlink() and path.read_bytes() == data, 'write guard altered existing files')


def check(bender,native,work,env):
    all_ports = os.environ.get('FASTA_PORTS','0')
    require(all_ports in ('0','1'), 'FASTA_PORTS must be 0 or 1')
    commands = {}
    for label, source in [('original', HERE/'fasta.ben'),
                          ('buffered', HERE/'variants/fasta-buffered.ben')]:
        image = work/f'{label}.img'
        build_image(bender,source,image,work,env,native)
        commands[f'{label} VM'] = [bender,'--no-jit',source]
        commands[f'{label} AOT'] = [image]
    require(seed_after(2100000) == 99786 and seed_after(5600000) == 136618,
            'canonical FASTA state trajectory differs')
    require(all(len(c) == MOD for c in cycles()), 'incorrect mapped cycle length')
    homo = cycles()[1]
    carried, reset = repeat(homo,2100000,3500000), repeat(homo,0,3500000)
    require(sum(x != y for x,y in zip(carried,reset)) == 2586854,
            'canonical RNG reset negative control differs')
    if all_ports == '1':
        commands.update(port_commands('fasta',work,env))
    for size in CHECK_SIZES:
        data = render(size)
        if size == 1000:
            require(data == (HERE/'expected/fasta.1000.out').read_bytes(), 'small FASTA reference differs')
        if size in (400000,700000):
            checked_digest(size,data)
            require(len(data) == {400000:4066745,700000:7116745}[size], 'canonical FASTA length differs')
        if size == 400000:
            check_nonoverwrite(work,data)
        for arm, argv in commands.items():
            z = run(with_argument(arm,argv,size),work,env,timeout=90)
            check_output(z,data,f'FASTA {size} {arm}')
    aot = 'native' if native else 'plain'
    print(f'Game FASTA ({aot} AOT): {len(commands)*len(CHECK_SIZES)} exact outputs; '
          f'full LCG period and both canonical digests checked; arms: {", ".join(commands)}')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
