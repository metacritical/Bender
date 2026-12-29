"""AI-authored measurement primitives for the micro panel: spin, timed run with peak RSS."""
import os, subprocess, sys, tempfile, time

SINGLE_THREAD_ENV = {'JULIA_NUM_THREADS': '1', 'OPENBLAS_NUM_THREADS': '1', 'OMP_NUM_THREADS': '1',
                     'VECLIB_MAXIMUM_THREADS': '1', 'MKL_NUM_THREADS': '1', 'GOMAXPROCS': '1',
                     'NUMBA_NUM_THREADS': '1', 'RAYON_NUM_THREADS': '1', 'BLIS_NUM_THREADS': '1',
                     'NUMEXPR_NUM_THREADS': '1', 'BENDER_NUM_THREADS': '1', 'LC_ALL': 'C'}
DARWIN = sys.platform == 'darwin'


def maxrss_bytes(ru):
    """ru_maxrss is bytes on macOS and KiB on Linux."""
    return ru.ru_maxrss if DARWIN else ru.ru_maxrss * 1024


def spin(spin_bin, ms=400):
    """Busy-spin to bring the core out of its idle clock state before each process."""
    if spin_bin and os.path.exists(spin_bin):
        subprocess.run([spin_bin])


def run_once(cmd, env, spin_bin, cwd=None, timeout=600):
    """Run one process: spin, then run it and reap with wait4 to get its peak RSS.

    wait4's rusage reports the child's own peak RSS (the same kernel counter /usr/bin/time
    prints) without a wrapper process; /usr/bin/time is SIP-protected on macOS and strips
    DYLD_* variables, which some ports (LuaJIT FFI) need.
    """
    if not hasattr(os, 'wait4'):
        raise OSError('live panel measurement requires POSIX wait4 for child peak RSS')
    spin(spin_bin)
    e = dict(os.environ)
    e.update(SINGLE_THREAD_ENV)
    e.update(env)
    for k in [k for k, v in e.items() if v is None]:   # None = remove from the environment
        del e[k]
    with tempfile.TemporaryFile() as fo, tempfile.TemporaryFile() as fe:
        t0 = time.time()
        p = subprocess.Popen(list(cmd), env=e, stdout=fo, stderr=fe, cwd=cwd)
        deadline = t0 + timeout
        while True:
            pid, status, ru = os.wait4(p.pid, os.WNOHANG)
            if pid:
                break
            if time.time() > deadline:
                p.kill()
            time.sleep(0.01)
        wall = time.time() - t0
        rc = os.waitstatus_to_exitcode(status)
        p.returncode = rc
        fo.seek(0); fe.seek(0)
        out, err = fo.read().decode(errors='replace'), fe.read().decode(errors='replace')
    return {'rc': rc, 'wall_s': wall, 'stdout': out, 'rss_bytes': maxrss_bytes(ru),
            'stderr_tail': err[-400:] if rc else ''}


def parse_rows(stdout):
    """Parse `lang,row,ms` lines."""
    rows = {}
    for line in stdout.splitlines():
        parts = line.strip().split(',')
        if len(parts) == 3:
            try:
                rows[parts[1]] = float(parts[2])
            except ValueError:
                pass
    return rows
