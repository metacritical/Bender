# Pure allocator policy fixture (AI-authored)

```sh
make test-allocator-policy-model
make test-allocator-policy-model ALLOCATOR_POLICY_TEST_FLAGS='-g -fsanitize=address,undefined -fno-sanitize-recover=all'
```

These tests link only the fake-callback policy, an edge-case test or a
separate direct-index reference model, and the repository's test-only outcome
table. They check single forwarding, arguments, `errno`, refusal and
nonpublication, the sticky first fault, and accounting after every operation
in a deterministic 100,000-event stream. An additional 1,001 forwarded calls
check that the faulted model stays frozen. A synthetic final-site counter is
seeded at `SIZE_MAX-1` to check the last committable event and forwarding after
the quota is exhausted. The static byte arrays are opaque
identities: nothing reads or writes them as allocator payloads.

The test mode for zero-size realloc is a **supplied contract**, not a probe of
the host's live allocator. No Bender runtime, interposition, thread/signal
attribution, ABI installation, or RSS measurement is involved. The pure
policy gate does not authorize or qualify inserting an observer into Bender.
