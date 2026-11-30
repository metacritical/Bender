# Try the cleaned GPT-4 TinyStories corpus

1. Inspect the Hugging Face dataset and choose deterministic, disjoint train and validation subsets.
2. Adapt the data preparation script without changing the Bender model or optimizer; run the same 450-update recipe as the previous TinyStories experiment.
3. Reload the new single-file checkpoint and report raw prompt continuations and held-out loss. Use a common held-out set to distinguish comparable metrics from in-corpus scores.