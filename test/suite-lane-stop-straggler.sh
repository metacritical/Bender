#!/bin/sh
# Use the already-built runtime; never rebuild here. Each batch mode gets a
# fresh process, and a printed marker is NOT sufficient: clean exit is required.
# RIPWIRE_TEST_DEPS: src/core/proc.c src/core/ev.c test/fixtures/lane-stop-straggler.ben
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
exec python3 - "$here" <<'PY'
import os
from pathlib import Path
import signal
import subprocess
import sys

root = Path(sys.argv[1])
runtime = root / "build" / "bender"
fixture = root / "test" / "fixtures" / "lane-stop-straggler.ben"
marker = "suite-lane-stop-straggler PASSED"
failed = False
for batch in (1, 4, 16):
    env = os.environ.copy()
    # Explicit profiling overrides NO_PROFILE; boot also accepts JANET aliases.
    for name in ("BENDER_PROFILE", "BENDER_PROFILE_OUT",
                 "JANET_PROFILE", "JANET_PROFILE_OUT"):
        env.pop(name, None)
    env.update(BENDER_LANES="0", BENDER_NO_PROFILE="1",
               BENDER_SPAWN_BATCH=str(batch))
    child = subprocess.Popen(
        [str(runtime), str(fixture)], cwd=root, env=env,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        text=True, start_new_session=True)
    timed_out = False
    try:
        output, _ = child.communicate(timeout=12)
    except subprocess.TimeoutExpired:
        timed_out = True
        # start_new_session makes this child's PID its private process-group ID.
        # Kill only this test's group, never other runtimes or the parent shell.
        try:
            os.killpg(child.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        output, _ = child.communicate()
    print(f"--- BENDER_SPAWN_BATCH={batch} ---", flush=True)
    print(output, end="" if output.endswith("\n") else "\n", flush=True)
    if timed_out:
        print(f"FAIL batch={batch}: timed out after 12s "
              f"(marker={'yes' if marker in output.splitlines() else 'no'}); "
              "clean exit required", file=sys.stderr, flush=True)
        failed = True
    elif child.returncode != 0:
        print(f"FAIL batch={batch}: exit status {child.returncode}",
              file=sys.stderr, flush=True)
        failed = True
    elif marker not in output.splitlines():
        print(f"FAIL batch={batch}: missing completion marker",
              file=sys.stderr, flush=True)
        failed = True
    else:
        print(f"PASS batch={batch}: marker and clean exit", flush=True)
sys.exit(1 if failed else 0)
PY
