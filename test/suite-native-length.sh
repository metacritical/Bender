#!/bin/sh
# AI-authored N1 actual-emitter tests with isolated source/ABI provenance.
# RIPWIRE_TEST_DEPS: tools/loop-executor.ben tools/loop-executor-plan.ben test/native-length-emit.ben test/native-length-differential.ben test/c/test-native-length.c test/c/test-native-length-differential.c test/n1-runner.py
set -eu
if [ -n "${N1_SOURCE:-}" ]; then
    if [ -n "${N1_OUT:-}" ]; then
        exec python3 test/n1-runner.py run --source "$N1_SOURCE" --out "$N1_OUT"
    fi
    exec python3 test/n1-runner.py run --source "$N1_SOURCE"
fi
if [ -n "${N1_OUT:-}" ]; then
    exec python3 test/n1-runner.py run --out "$N1_OUT"
fi
exec python3 test/n1-runner.py run
