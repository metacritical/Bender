# Train a Bender MicroGPT on TinyStories

1. Check the Karpathy TinyLlamas reference and available Bender training code; select a practical corpus subset and model budget.
2. Adapt the experiment for story windows, held-out story evaluation, and prompt continuation. Prepare a bounded real TinyStories sample.
3. Verify the training and inference paths, train across CPU workers, and save and reload a single checkpoint. Report output samples and the gap from TinyLlamas.