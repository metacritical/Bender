# Opt-in PC0 native executor direct entry

AI-authored implementation under user direction; no commits or pushes.

1. Inspect production emitter and existing native correctness harnesses; coordinate control schema and freeze expectations with Terra.
2. Add a bounded opt-in PC0 direct-entry emitter path while preserving the exact generic arbitrary-PC resume path, default output, telemetry, polls, capture reads, and exits.
3. Evaluate a separately selectable bounded numeric-guard arm; implement only if the emitter can establish a sound proof, otherwise record a concrete no-go.
4. Add focused correctness tests for paths, slot/PC state, interrupts and exceptional numeric values; run relevant native/golden suites.
5. Build and verify linked activation for Mandelbrot and a second ordinary workload; freeze metadata and notify Terra once all compute stops.