# Poll v2 02d: restored-frame refusal policy

AI-authored audit and focused regression fixture. No runtime change, native dispatch, or public protocol implementation is introduced.

## Policy

Ordinary fiber unmarshalling remains supported, including while an unrelated v2 attachment exists. Restored frames have no v2 sidecar and noncreating `bender_native_frame_v2_lookup` returns zero. This is the trusted-observation refusal policy required of future 03/08 admission, not an error from ordinary unmarshal. No cold census, restored authority, or serialized sidecar is permitted. A later supported frame creation on the restored fiber gets a fresh identity only for that new frame. This increment does not implement or test public admission APIs that do not yet exist.

## Write-site audit

Audit searched `src` C sources for frame/prevframe/stackstart assignments and inspected the frame module and recovery cleanup. Observation comparisons in native_private/native_return/native_inline are reads, not creation paths.

| Site | Identity treatment / coverage |
| --- | --- |
| `fiber.c:357` fiber free | Existing recovery clear retires sidecars; covered by frame transaction tests. |
| `fiber.c:560-563` reset | Existing clear and reset reservation/commit; covered by reset and callback frame fixtures. |
| `fiber.c:945-948` funcframe | Existing gated transactional push; frame fixture. |
| `native_frame_v2.inc` cold funcframe | Existing reserve then frame/header commit; frame fixture. |
| `fiber.c:1066,1112-1115` tail | Existing reserve/commit fresh identity; tail fixtures. |
| `fiber.c:1140-1145` C frame | Existing gated push; frame fixture. |
| `fiber.c:1162-1163` pop | Existing retire before restoring previous offset, including after last detach; frame fixture. |
| `vm.c:4015` completion | Existing recovery clear; no frame construction. |
| `marsh.c:1305-1307` decode defaults | New GC fiber has empty offsets, no sidecar creation. |
| `marsh.c:1423-1428` restored headers | Decodes env/PC/link/flags/function only; never copies native sidecars or serials. |
| `marsh.c:1466-1472` decode exposure | Sets validated offsets/status after payload; no v2 identity creation. New unmarshal fixture checks every restored link. |
| `marsh.c:384-423` serialization | Explicit frame fields and values only; sidecars are absent from wire format. |
| `state.c:93,98` VM save/load | Existing snapshot guard refuses live native authority; not ordinary value unmarshalling. |

No new runtime hook is needed: deserialization already satisfies the zero-identity policy. Adding a redundant clear/census would alter behavior or introduce unnecessary work.

## Focused evidence

`test-native-unmarshal-v2` creates a source frame with a live v2 attachment, serializes it, and unmarshals twice. It checks source identity remains unchanged, every restored frame observation is zero, global identity count is unchanged, stack/status fields round-trip, and later supported frame creation has a distinct nonzero identity while its restored parent remains zero. Pop retires only the new identity.

`test-native-unmarshal-v2-mutant` deliberately assigns an identity to a restored frame; the zero-observation check must reject it with a stable diagnostic in both arenas. `EXTRA_TEST_FLAGS=-fsanitize=address` instruments both runtime and fixture. The test fixture uses allocated GC definitions/closures, not stack-backed serialized objects.

Default-off identity is structural: this patch changes only Makefile, a test, and this document; there are no runtime sources, headers, or build source lists changed. The generated runtime amalgamation and executable are compared against HEAD separately in the implementation report.
