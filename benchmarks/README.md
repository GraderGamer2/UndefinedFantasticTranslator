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
text offline using the development utility described below; no dataset is bundled or automatically fetched. Record revision,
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


## Pinned FLORES+ v5 export (development only)

The publisher's dataset is gated. Review and personally accept the terms at
https://huggingface.co/datasets/openlanguagedata/flores_plus before obtaining
an authorized local Git checkout. Do not commit or publish reference text.
The exporter does not access the network or credentials. It verifies the
full supplied Git commit and reads its exact devtest JSONL blobs (or verifies
locally materialized LFS files against their pinned SHA-256 pointers).
It checks the split, ISO language/script, empty variant, unique IDs and
all 1012 rows per language; joins by ID rather than input file order.
It writes private source.txt, reference.txt and manifest.json to a new output
directory, including attribution, revision, IDs and input/output digests.
The checkout's upstream authenticity still needs independent verification.
Use an external private directory, not the repo or artifact output.

    python3 -B tools/export_flores.py --accept-dataset-terms --checkout /path/to/authorized/flores_plus --revision FULL_40_HEX_COMMIT --source en --target id --output /private/new-evaluation-directory

Use a revision that contains the v5 JSONL format; earlier Parquet formats
are intentionally not accepted. App code zh-Hans maps to FLORES+ cmn_Hans,
not NLLB's zho_Hans. The normal Bokmal variant is selected, not Radical
Bokmal. Python is development-only, standard library only, not packaged.

For the same aligned English-to-Indonesian files, compare the actual runtime
with the optional final CLI argument nllb or marian-en-id:

    ./build/uft_benchmark --accept-model-terms nmt en id /private/new-evaluation-directory/source.txt /private/new-evaluation-directory/reference.txt 2 Q4_K_M 0 nllb
    ./build/uft_benchmark --accept-model-terms nmt en id /private/new-evaluation-directory/source.txt /private/new-evaluation-directory/reference.txt 2 Q4_K_M 0 marian-en-id

Install each model explicitly first. Both run the same controller/adapter
path and identical benchmark timing, structural checks and metric. The
reported warm_median_request_ms excludes the first request (which includes
model loading); the existing median includes all requests. Neither statistic
excludes failed rows; coverage and failures are reported separately. The
hybrid warm metric still includes per-request model loads. Full FLORES+
evaluation and external metric parity remain pending; no gated data was
retrieved in this batch.

## Repeatability diagnostic

With the licensed NLLB package already installed and the GUI closed, run `bash scripts/check-nmt-repeatability.sh build/uft_benchmark`. Only the five project-authored smoke rows are used. It compares exact framed output SHA-256 fingerprints across two fresh default two-thread processes, one one-thread process and two fresh AVX2-limited two-thread processes. CT2_FORCE_CPU_ISA and oneDNN's separate ISA cap are diagnostic overrides, not runtime defaults. The script records CPU identity, input fixture digests, scores, latency and matches/differences; no output text is printed. A digest is not anonymization: do not use the explicit final `--fingerprint` benchmark option on sensitive text or publish private corpus fingerprints. Comparisons are descriptive, not a quality guarantee; same-run matches do not prove cross-host repeatability. The previous 83.613/86.501 chrF2 variation is unresolved. CI runs this only for a commit with [nmt-repeat] and the real-model smoke opt-in, using the same already downloaded model.

### Build #25 controlled result

Run https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47047230638 used an Intel Xeon 6975P-C. Five smoke rows; exact output fingerprints matched within each group:

| Configuration | chrF2 | Fingerprint group |
|---|---:|---|
| Default A, 2 threads | 86.501 | A |
| Default B, 2 threads | 86.501 | A |
| Default, 1 thread | 86.501 | A |
| CT2 and oneDNN AVX2 caps A, 2 threads | 83.613 | B |
| CT2 and oneDNN AVX2 caps B, 2 threads | 83.613 | B |

A = a8ec76cc87702920c9038c7aad46a826d6ed7a4cc1c6cc9963ff6e13f604e8e3; B = ab920baec80e78ed0a450b5397717f2a4f6e54f912ffcb0df5dd963e3d1a5c5e. This reproduces the historical score pair by changing the combined ISA settings on a single host. It does not isolate CT2 vs oneDNN, prove all earlier score differences have the same cause, establish representative accuracy, or measure Ryzen 7735HS. No production ISA override. Use consistent hardware, model, backend and fixture fingerprints for optimization comparisons.

## Extended project-authored illustrative fixtures

`extended.en.txt` and `extended.id.txt` contain 12 aligned synthetic rows covering bank ambiguity, negation scope, privacy, localized decimal values, dates/times, technical acronyms, literal placeholders, temporal ordering, concessive clauses, idiom, postponement and quantifier scope. Reference translations are project-authored single examples, not a professionally adjudicated corpus. Run the existing benchmark with these files; scores are separate from the five-row smoke and do not prove semantic preservation. CI opt-in [extended-eval] uses the existing downloaded NLLB fixture, reports coverage and structural flags, and is diagnostic/non-blocking. No new model download. Build #27 passed the 12-row diagnostic: 12/12, chrF2 75.923, one structural flag, no failed rows; no claim of semantic correctness. The original five-row score was 86.501, a separate corpus.

## Long-document assembly and multilingual direction diagnostics

`uft_nmt_long_smoke --accept-model-terms /path/to/verified/nllb-package` uses five project-authored passages joined into one line, verifies actual SentencePiece count exceeds 510, checks every planned chunk fits, independently translates each chunk and compares exact assembled output with the document path (including a CRLF boundary, surrounding spaces/tabs and a trailing short line). It requires the context-loss warning, monotonic completion progress and no partial result when cancelled. This tests assembly and lifecycle, not whether the model preserves all meaning. A model that fails to terminate within its decoding budget is reported as a failure, not silently truncated. Opt-in [long-nmt] CI is diagnostic/nonblocking until real-model behavior is established.

The same five smoke rows now have project-authored Japanese, German, Bokmal, Nynorsk and Arabic references as well as Indonesian. `bash scripts/check-multilingual.sh build/uft_benchmark` evaluates 12 separate directions with English and reports coverage, structural flags and chrF2 per direction. No additional model downloads; explicit [multilingual-eval] CI opt-in. References are illustrative, unreviewed single translations; script failure is visible even though the diagnostic step is nonblocking. Do not average scores across directions or infer broad quality from these tiny fixtures. Build #28 passed the long-document and all 12 multilingual direction diagnostics. Shell syntax and mocked success/failure execution for all 12 directions passed locally; exact script Git blob matched.

### Build #28 real-model results

Run https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47051648074 ; 816 source tokens, two chunks, 1544 output bytes, exact independent-segment assembly and cancellation passed. All five rows completed in every direction. The NLLB en→id five-row smoke returned 83.613, the previously observed ISA-sensitive score; exact backend attribution for this run is not measured.

| Direction | chrF2 | Flagged rows |
|---|---:|---:|
| en→id | 83.613 | 0 |
| id→en | 84.411 | 1 |
| en→ja | 65.994 | 0 |
| ja→en | 83.807 | 1 |
| en→de | 81.960 | 0 |
| de→en | 83.807 | 1 |
| en→nb | 95.566 | 1 |
| nb→en | 79.855 | 0 |
| en→nn | 57.755 | 1 |
| nn→en | 73.606 | 0 |
| en→ar | 53.049 | 1 |
| ar→en | 73.832 | 1 |

60/60 requests completed, seven flagged rows. Small single-reference fixtures are not a comparative language-quality ranking. The benchmark additionally reports number_flags, acronym_flags, placeholder_flags and line_break_flags separately from the number of flagged rows. Multiple categories can apply to one row. Expanded placeholder recognition changes the structural-check policy; compare old and new flag totals cautiously. No raw hypotheses, source or reference text emitted.

## Differential metric validation

Reference reviewed: https://github.com/mjpost/sacrebleu/blob/v2.5.1/sacrebleu/metrics/chrf.py . The native implementation's per-row clipped counts, missing reference-order handling and effective-order precision/recall aggregation match the inspected formula. This does not establish executable parity. Run `python3 -B tests/check_chrf.py build/uft_chrf_probe` for 136 synthetic independent-reference comparisons. All passed locally with GCC 14.2, C++23, O3, Zen 3 and LTO; the exact native metric header/source, probe and Python script hashes matched staged Git blobs. For external executable parity install SacreBLEU 2.5.1 separately in a development venv and append `--sacrebleu`. CI [metric-parity] creates an isolated venv and installs that version explicitly; transitive package dependencies are not pinned. This opt-in diagnostic has no runtime dependency or external corpus fetch. SacreBLEU is not installed in the local development container, so external executable comparison remains pending. Do not use the synthetic command-line probe with private data.

### Build #29 category-specific results

All 60 multilingual requests and 12 extended en→id requests completed. Extended chrF2 75.923; one row flagged. Across multilingual directions six rows had flags: id→en, ja→en, de→en each one numeric; en→nb one acronym; en→nn one row with numeric and acronym; en→ar one acronym. No placeholder or line-break flags. This reports heuristic categories, not confirmed errors; the actual outputs were not logged or reviewed. Do not claim correction or semantic ranking. See https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47052756261 .

### Build #30 metric parity

The actual SacreBLEU 2.5.1 package comparison passed all 136 synthetic corpora at absolute tolerance 1e-9, as did the independent Counter reference. No native metric algorithm change. CI run https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47054153083 . This verifies tested chrF2 behavior only, not BLEU/COMET or semantic validity. NLLB five-row smoke 86.501; real 816-token long-line test (two chunks, 2039 output bytes) passed exact independent-chunk assembly, integer/piece count parity and cancellation. The differing output length from build #28 is not a controlled quality comparison.

The benchmark additionally reports process-wide user and system CPU milliseconds (including load, verification, evaluation and inference). The separate matched target diagnostics artifact enables sequential local thread sweeps or explicit individual NMT/LLM/hybrid configurations. See docs/target-validation.md. Not an energy measurement, no automated production tuning. Mocked shell test passed single NMT, single LLM and available-thread sweep argument handling; actual packaged benchmark and target results pending.

## Explicit back-translation experiment

With an installed authorized NLLB model and the GUI closed, run:

    ./build/uft_benchmark --accept-model-terms nmt en id benchmarks/extended.en.txt benchmarks/extended.id.txt 2 Q4_K_M 0 nllb --roundtrip

Only NLLB NMT, at most 64 aligned rows and 4096 source bytes per row. For each successful forward result, reverse the explicit languages and translate the raw hypothesis back using the same model. Compare that reconstruction with the original source using separate corpus chrF2 and exact-row counts. Report reverse failures and time separately; forward failures also reduce round-trip coverage. If incomplete, the metric is labeled partial/non-comparable. Forward request timings in this diagnostic exclude reverse-call duration, but interleaving reverse inference changes cache behavior; do not compare them with ordinary standalone forward timings. Process RSS and CPU times include both directions. Benchmark scoring accepts hypotheses of at most 128 KiB; larger primary outputs count as failed evaluation rows and oversized alternatives as incomplete pairs. No text logged. The opt-in [roundtrip] CI step reuses the existing NLLB fixture; actual execution pending.

Same-model round-trip agreement can conceal omissions, invented information and systematic errors. It also penalizes valid paraphrases. Never equate its score with forward translation accuracy, calibrated confidence, semantic similarity or candidate preference. No new runtime translation behavior or automatic back-translation.

### Build #32 round-trip experiment

Run https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47059250125 : all 12 forward and reverse rows succeeded. Forward corpus chrF2 75.923; reconstructed English chrF2 77.475; three exact reconstructions; total reverse request time 7068.662 ms. These are different comparisons, not an accuracy improvement or confidence estimate. No automatic scoring changes.

### Bounded row diagnostics and paired NMT comparison

The optional final --row-flags argument (instead of --roundtrip or --fingerprint) emits the one-based IDs of failed/structurally flagged rows and four boolean warning categories, limited to 64 rows. Use only public synthetic fixtures when sharing row diagnostics. CI uses this for the 12-row extended corpus. No raw text or per-row text digests printed. The benchmark now reads stable bounded regular files in blocks; final links, FIFOs and changed files are rejected, LF/CRLF alignment preserved. Empty rows are still subject to the metric's validation.

The existing opt-in Marian runtime smoke accepts an optional --compare NLLB_PACKAGE SOURCE.txt REF.txt after --accept-model-terms. It uses the same already verified Marian package after local import and the existing NLLB fixture (when both CI opt-ins are set); no new network transfer for the comparison itself. At most 64 valid nonblank rows, 4096 bytes per source/reference row. Two threads, fixed order NLLB then Marian, sequential model release, first and warm-median request latency, failures and structural flags, exact agreement and chrF2 on shared successful rows. Any incomplete coverage is reported as partial and diagnostic failure. No per-model RSS from the shared process; caching/order effects remain. These are small project-authored examples, not representative quality or speed claims. Actual paired run pending. Use separate process benchmarks for hardware and RSS comparisons.

### Build #33 paired NMT comparison

Run https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47060666874 ; same 12 extended en→id rows, two CPU threads, NLLB then Marian in a shared process, sequential release. NLLB 12/12, chrF2 75.923, one flagged row, first request 2575.746 ms, warm median 390.903 ms. Marian 12/12, chrF2 71.980, two flagged rows, first request 338.217 ms, warm median 52.579 ms. Four exact inter-model agreements; no failed rows. Marian warm median was about 7.43x faster in this particular comparison. No per-model RSS from a shared process, and fixed order/cache effects remain. NLLB retains the default; the small corpus cannot support a universal preference. NLLB extended row flags identified row 4 numeric only. Without reviewing actual output, this is an advisory warning, not a confirmed numerical error.

## Second native reference metric: BLEU-4

The development benchmark reports `metric_bleu=uft-bleu-v1|tok:13a|case:mixed|smooth:exp|eff:no|refs:1` alongside the existing chrF2 signature. This is corpus BLEU-4, one reference per row, clipped word n-gram matches, corpus brevity penalty, case-sensitive mteval-v13a tokenization, exponential smoothing and fixed order. A corpus without hypothesis 4-grams or unigram matches scores zero, not a sentence-level effective-order score. The 13a tokenizer is reported only for en/id/de/fr/es/nb/nn targets; ar/ja/ko/zh-Hans return NA_unsupported_target_tokenization. For reverse diagnostics the original source language is the score target. Use chrF2 for all supported targets; compare scores only with identical language direction, corpus, coverage and metric signature. Partial coverage is labeled not comparable. Primary and paired hybrid scores plus explicit paired NLLB/Marian diagnostics use the same reference conventions; do not interpret either BLEU or chrF2 as semantic confidence.

Independent differential regression: `python3 -B tests/check_bleu.py build/uft_bleu_probe` (172 synthetic corpora, plus malformed UTF-8 rejection). Add `--sacrebleu` in a separate development environment containing SacreBLEU 2.5.1 to compare directly. The explicitly selected CI [metric-parity] step requires both metric checks to pass. Local independent comparisons passed; actual pinned package and integrated inference results pending. No Python/runtime dependency introduced. See https://github.com/mjpost/sacrebleu/tree/v2.5.1 .

Dataset review: the current official FLORES and FLORES+ files require authorized access; use the existing offline exporter with legitimate local snapshots. The publicly accessible Tatoeba Challenge authors warn of test contamination for existing OPUS-MT models, so it is not a clean release-selection reference set for our Marian adapter. See https://github.com/Helsinki-NLP/Tatoeba-Challenge/blob/bd05f087e91e359a88594bd6d6c99a079e0ac621/README.md . No benchmark corpus acquired or embedded by this change.

Build #38 verified the 136 chrF2 and 172 BLEU-13a synthetic cases directly against SacreBLEU 2.5.1. Five-row NLLB en→id BLEU 78.223; on the paired 12-row fixture NLLB chrF2/BLEU 75.923/59.879 and Marian 71.980/51.516. These are CI synthetic-corpus diagnostics, not a broad model ranking or semantic-quality measurement. https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47074681124 .

The consolidated preview diagnostics bundle includes all existing synthetic smoke/extended text files, source commit and first-test guide. These are not representative licensed reference corpora. Build #40 retained the five-row chrF2 86.501 / BLEU 78.223; see the linked Actions logs in CHANGELOG.md.
