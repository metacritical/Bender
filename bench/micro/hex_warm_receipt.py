"""AI-authored offline reader for the normalized warm hexadecimal round trip.

Ports the R39–R41 duration/receipt rules. Synthetic input is explicitly
separate; neither mode establishes execution, independent quiet, or a win.
"""
from hashlib import sha256
import re

ARMS = ('bender-aot-stock','julia','c','bender-aot-clz','sbcl','rust','bender-aot-number','bender-vm')
SECONDS = 1_000_000_000
FLOOR_NS = 100_000
KERNEL_LIMIT_NS = 60 * SECONDS
OUTER_LIMIT_NS = 90 * SECONDS
WALL_DRIFT_NS = 10_000_000
DURATION = re.compile(rb'hex-warm-v1 (synthetic|monotonic) 64 ([1-9][0-9]{0,10}) (1000000|1000000000)\n')


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def parse_duration(arm, mode, raw):
    """Read exact integral nanoseconds from one complete clock marker."""
    need(arm in ARMS,'unregistered warm arm')
    need(mode in ('synthetic','monotonic') and isinstance(raw,bytes),'invalid warm receipt or clock mode')
    match = DURATION.fullmatch(raw)
    need(match is not None and match[1].decode('ascii') == mode,'invalid warm receipt or clock mode')
    ticks, hz = map(int,match.groups()[1:])
    need(hz == (1_000_000 if arm == 'sbcl' else SECONDS),'wrong tick unit for arm')
    ns = ticks * (SECONDS // hz)
    if mode == 'synthetic':
        need(ns == 125_000,'synthetic sentinel mismatch')
    else:
        need(FLOOR_NS <= ns <= KERNEL_LIMIT_NS,'duration outside resolution or timeout bound')
    return ns


def check_sample(arm, receipt, stdout, stderr, oracle, launch, *, mode):
    """Validate a single caller-supplied observation against separate launch and output inputs.

    The outer wall envelope is only a consistency check, never the warm score.
    This reader neither runs an arm nor grades a set of measurement windows.
    """
    fields = ('argv','cwd','env')
    need(all(k in launch and k in receipt and receipt[k] == launch[k] for k in fields)
         and type(receipt.get('exit')) is int and receipt['exit'] == 0,'bad trial command or exit')
    need(isinstance(launch['env'],dict) and launch['env'].get('HEX_WARM_CLOCK') == mode,
         'wrong timing mode in effective environment')
    need(isinstance(stdout,bytes) and isinstance(stderr,bytes) and isinstance(oracle,bytes)
         and stdout == oracle and sha256(stdout).hexdigest() == receipt.get('stdout_sha256')
         and sha256(stderr).hexdigest() == receipt.get('stderr_sha256'),'changed trial output')
    # Historical R41 did not serialize a byte count; if supplied, it must
    # agree exactly with the independently supplied oracle.
    if 'stdout_bytes' in receipt:
        length = receipt['stdout_bytes']
        need(type(length) is int and length == len(oracle),'changed trial output length')
    ns = parse_duration(arm,mode,stderr)
    outer, start, stop = (receipt.get(k) for k in ('outer_wall_ns','before_wall_epoch_ns','after_wall_epoch_ns'))
    need(all(type(x) is int for x in (outer,start,stop)) and ns <= outer <= OUTER_LIMIT_NS
         and 0 < start <= stop,'invalid wall envelope')
    need(abs(stop-start-outer) <= WALL_DRIFT_NS,'wall/monotonic clock disagreement')
    return ns,start,stop
