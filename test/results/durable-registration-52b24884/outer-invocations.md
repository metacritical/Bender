# Outer invocation provenance — retrospective transcription

AI-authored after execution, transcribed from the tool calls visible in the agent
conversation. **Not a contemporaneous machine command journal**, and not an
exported raw tool transcript. No raw transcript file was available. The recorded
job identifiers associate the invocations with captured logs and natural exits;
inner runner command/provenance files were written contemporaneously.

Working directory for the successful complete restart:
`/private/tmp/bender-registration-restart.zlyKIT/source`.
The external checkout was `git archive 52b24884` plus the exact registration
54dee2... and test repair569899... patches (full hashes in README/freeze).

All four outer shell invocations used these exact environment statements:

```sh
E=/private/tmp/bender-registration-restart.zlyKIT/evidence
export XDG_CACHE_HOME=/private/tmp/bender-registration-restart.zlyKIT/cache BENDER_AOT_TEST_ROOT=/private/tmp/bender-registration-restart.zlyKIT/aot TMPDIR=/private/tmp/bender-registration-restart.zlyKIT/tmp
unset BENDER_NO_PROFILE BENDER_PROFILE BENDER_PROFILE_OUT BENDER_GC_SCOPED_FULLROOTS BENDER_GC_SCOPED_MODE PYTHONOPTIMIZE
export CC=/usr/bin/clang CFLAGS='-O1 -g -ffp-contract=off' LDFLAGS=''
```

These statements overlay the harness shell's inherited environment. The **complete
outer shell environment was not snapshotted**; other inherited values are unknown
in this archive. Do not infer they were absent. The focused runner sanitizes its
subprocess environment as documented; actual inner control values are journaled.
The earlier direct Python standalone comparison invocations did record full
environments externally; committed copies filter unrelated values as documented.

## Contracts + default suite

Job `bash-8923c6650cd14d46`; natural job exit0. Exact executed tail after the
common environment above (`set -eu` preceded it):

```sh
/usr/bin/clang --version > "$E/compiler-version.txt"
set +e
python3 test/native-pure-fallback-runner-test.py > "$E/contracts.out" 2> "$E/contracts.err"
status=$?
printf '%s\n' "$status" > "$E/contracts.exit"
if [ "$status" -ne 0 ]; then exit "$status"; fi
make 'BENDER_BUILD="\"registration-52b24884\""' test > "$E/default.out" 2> "$E/default.err"
status=$?
printf '%s\n' "$status" > "$E/default.exit"
exit "$status"
```

Saved logs/exits are `restart/contracts.*`, `restart/default.*`. Successful
bootstrap output includes expanded compiler arguments and the literal build ID.

## Shared native pure-fallback

Job `bash-cf60b08b580d45aa`; natural job exit0. After common environment:

```sh
set +e
make 'BENDER_BUILD="\"registration-52b24884\""' test-native-pure-fallback > "$E/pure-fallback.out" 2> "$E/pure-fallback.err"
status=$?
printf '%s\n' "$status" > "$E/pure-fallback.exit"
exit "$status"
```

Saved outer logs/exits: `restart/pure-fallback.*`. Actual 52-command inner journal:
`pure-fallback/commands.json`; immutable input/artifact seals:
`pure-fallback/provenance.json`.

## Native LENGTH

Job `bash-0ca84607e08c4948`; natural job exit0. After common environment:

```sh
export N1_OUT=/private/tmp/bender-registration-restart.zlyKIT/n1-focused
set +e
make 'BENDER_BUILD="\"registration-52b24884\""' test-native-length > "$E/native-length.out" 2> "$E/native-length.err"
status=$?
printf '%s\n' "$status" > "$E/native-length.exit"
exit "$status"
```

Make's captured output explicitly shows
`CC='/usr/bin/clang' N1_TEST_CFLAGS='-O1 -g -ffp-contract=off' N1_TEST_LDFLAGS=''`.
Saved logs/exits: `restart/native-length.*`. Inner records under `native-length/`.

## Safe N1 negatives

Job `bash-2ed5b4ba832d4ae8`; natural job exit0. Same common environment, except its
unset statement also included `N1_OUT N1_SOURCE`, followed by:

```sh
export N1_TEST_CFLAGS='-O1 -g -ffp-contract=off' N1_TEST_LDFLAGS=''
set +e
python3 test/n1-runner-negative.py /private/tmp/bender-registration-restart.zlyKIT/n1-focused/source > "$E/n1-negatives.out" 2> "$E/n1-negatives.err"
status=$?
printf '%s\n' "$status" > "$E/n1-negatives.exit"
exit "$status"
```

Saved logs/exits: `restart/n1-negatives.*`. Per-negative actual argv/status records:
`n1-negatives/results.json`. Matching compiler and N1 flags are essential to its
source-manifest verification.

## Earlier attempts

First preparation build job `bash-b381587f886a4f60` failed before bootstrap due to
SDK discovery; preserved original outer command text/logs under
`initial-attempt/preparation-attempt-1/`. Successful SDK-aware build/full-suite job
`bash-a3e792cc8544462d` exited2 at original future readiness assertion, preserved
in `initial-attempt/default.*`. Exact baseline build `bash-c86867aa51fb415a` exited0.
The two unchanged comparison runs and single corrected run were foreground Python
`subprocess.run` calls recording argv/environment/runtime hashes before invocation,
result and full captured logs afterward; see their `command.json`/`result.json`.
The corrected call used timeout300; natural exit0 occurred without timeout.

No initial partial-pass evidence is substituted for the successful complete restart.
The first failure and inconclusive unchanged21/21 runs remain separate.
