# Larger parallel MicroGPT and durable Bender sources

1. Check which MicroGPT files survived and choose a larger CPU-friendly model and training budget.
2. Save `microgpt.ben` and `microgpt-parallel.ben` outside the ephemeral scratch directory, retaining compatible entrypoints. Add the bigger preset and verify it on a small corpus.
3. Train the larger model across persistent CPU workers, save one model file, reload it, and report held-out loss and the exact paths.