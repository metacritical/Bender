"""AI-authored untimed FP correctness helpers; not a measurement build recipe."""
import os
from pathlib import Path
import re
import shutil

from qualification_runtime import check_output, run
from game_correctness_ports import port_commands

STRICT = ('-std=c11','-O2','-fno-fast-math','-ffp-contract=off')


def compiler(env):
    cc = shutil.which(env.get('CC','cc'),path=env.get('PATH'))
    if not cc:
        raise ValueError('strict reference requires a C compiler via CC')
    return Path(cc).absolute()


def compile_strict(cc, src, app, work, env):
    z = run([cc,*STRICT,'-Wall','-Wextra','-Werror',src,'-o',app,'-lm'],work,env,timeout=120)
    check_output(z,b'',f'build {app.name}')
    if not app.is_file():
        raise ValueError(f'compiler emitted no {app.name}')


def enabled(key):
    value = os.environ.get(key,'0')
    if value not in ('0','1'):
        raise ValueError(f'{key} must be 0 or 1')
    return value == '1'


def source_fp_ports(case, work, env):
    arms = port_commands(case,work,env)
    for arm in ('sbcl','sbcl-best'):
        # Suppress source style warnings about ignored loop counters, not
        # ordinary warnings or evaluation errors.
        command = arms[arm]
        load = command.index('--load')
        arms[arm] = [*command[:load], '--eval',
                     '(declaim (sb-ext:muffle-conditions style-warning))', *command[load:]]
    return arms


def check_fp_output(result, expected, n, arm, native):
    # Registration is packaging evidence, not proof of execution.
    if native and arm == 'AOT' and re.fullmatch(rb'native_init: registered [1-9][0-9]* wrappers\n',result.stderr):
        result.stderr = b''
    check_output(result,expected,f'N={n} {arm}')
