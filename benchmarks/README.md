# Offline evaluation protocol

The development-only uft_benchmark executable is not included in the AppImage.
Build with -DUFT_BENCHMARK=ON and the desired inference backend(s), using the
pinned dependency instructions in README.md. Close the GUI first. Review model
terms before use. It never downloads models, reads no translation history,
and prints only aggregate evaluation data to stdout; no persistent report is
created automatically. Input files are explicit arguments and must be aligned
UTF-8 text, one nonempty segment per line, at most 10,000 rows and 8 MiB per file.

Example (from repository root, after installing the NLLB model):

    ./build/uft_benchmark --accept-model-terms nmt en id benchmarks/smoke.en.txt benchmarks/smoke.id.txt 8 Q4_K_M 0

For HY-MT or hybrid select llm or hybrid, a registered quant, and GPU layers
0–16 (0 = CPU). The model license still applies; no HY-MT weights in CI.
GPU layers are requested, not measured. All runs use the same source/reference
alignment. Compare one direction at a time with identical hardware, quant,
thread count and dataset revision; run multiple repetitions. The first request
includes loading and integrity checks. Hybrid intentionally unloads both
models for every segment, so latency includes repeated model initialization.
Process peak RSS is Linux getrusage maximum for this process, not GPU VRAM,
not instantaneous RAM and not whole-system usage.

The five smoke rows are project-authored illustrative translations, not a
human-validated benchmark. They exercise the evaluation path and are not
suitable for deciding model quality. No score threshold is used for them.
For a substantive external evaluation use a pinned revision and aligned
devtest split from https://huggingface.co/datasets/openlanguagedata/flores_plus
(FLORES+; check the dataset license and attribution requirements before use).
Select corresponding row IDs for eng_Latn, ind_Latn, jpn_Jpan, deu_Latn,
nob_Latn and nno_Latn (consult the revision-specific language metadata).
Export corresponding source and target reference columns to aligned plain
text offline; no dataset is bundled or automatically fetched. Record revision,
split, IDs, directions, model digests, program commit, hardware and settings.
Norwegian is NMT-only with the current LLM registry. Compare reciprocal
directions where supported. For other genres use independently reviewed
references and separate test suites rather than mixing them into FLORES.

Metric: corpus character n-gram F-score, order 1–6, beta 2, case-sensitive,
whitespace excluded, effective order, single reference per segment, Unicode
scalar values (not UTF-8 bytes), no normalization. Per-segment clipped matches
are accumulated before computing precision and recall. The metric follows the
chrF2 definition and is intended for cross-checking against SacreBLEU
(https://github.com/mjpost/sacrebleu); full parity testing remains pending.
A score on a partial successful subset is explicitly marked not comparable;
hybrid paired scores use only segments where both raw candidates succeeded.
Errors and incomplete hybrid rows are counted and cause a nonzero exit code.
The reported scores are overlap metrics, not semantic confidence or evidence
of correctness. BLEU, COMET and independent bilingual error assessment remain
separate future work. Do not choose the production default from the smoke rows.
