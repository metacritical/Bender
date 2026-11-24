#!/bin/sh
# AI-authored standalone Stage A check, not a runtime integration test.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/captured-stage-a.XXXXXXXX")
cd "$root"
./build/bender test/native-captured-state-emit.ben "$tmp/captured-generated.c"
python3 - "$tmp/captured-generated.c" <<'PY'
import pathlib, sys
s = pathlib.Path(sys.argv[1]).read_text()
assert 'bender_env_valid' not in s and 'bender_native_revalidate' not in s
assert s.count('v[4] = s[2]') == 1
for k in range(13):
    assert f'CAP_BEFORE({k})' in s and f'CAP_AFTER({k})' in s
assert 'CAP_BEFORE(13); CAP_EXIT(13)' in s
assert 'env->offset < 0' in s
PY
${CC:-cc} -std=c11 -Wall -Wextra -Werror -Wno-unknown-pragmas -ffp-contract=off -fno-fast-math \
  -I build -I "$tmp" test/native-captured-state.c build/libbender.a -lm -ldl -lpthread -o "$tmp/model"
"$tmp/model"
echo "AI-authored captured-state Stage A model checks passed; artifacts: $tmp"
