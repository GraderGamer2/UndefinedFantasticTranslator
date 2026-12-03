# Development roadmap

Read alongside AGENTS.md. A checked item denotes implemented source or a verified test, not a production-readiness claim.

## Phase 1 — Foundation (in progress)
- [x] Repository structure, complete handoff, roadmap, changelog and build configuration.
- [x] C++23 backend contract, request validation, missing-engine errors and cancellable single-job worker with blocking wait.
- [x] Private application root and cache redirection before GUI initialization.
- [x] Initial native Wayland-only GTK frontend compiled in foundation build #1; current preview and actual desktop launch unverified.
- [x] Zen 3 release flags and CMake IPO configuration; core locally compiled directly with GCC 14 and LTO.
- [x] Local core tests for storage, symlink rejection, missing backends, cancellation and concurrent-submission rejection.
- [ ] Verify Wayland launch, CJK/RTL/IME/clipboard, filesystem writes, and idle wakeups on Debian 13. Build #34 passed the packaged headless Wayland UI contract; target GNOME, IME, clipboard, idle and filesystem acceptance remain open.
- [x] Connect worker completion and cancellation to GTK main context, including deferred close while a job runs; new GUI path awaits CI/on-device verification.
- [x] Event-driven translation progress with bounded integer updates, job IDs and weak window references; build #12 passed integrated CI.
- [ ] Test progress, cancellation and lifecycle on Wayland. Build #34 passed packaged model-free worker release/cancellation delivery. Added explicit installed NLLB packaged GUI inference/progress/cancel/recovery/release/reload diagnostic, build #39 passed real NLLB packaged GUI lifecycle, limited network trace and HOME final-state checks. Target desktop acceptance remains open.
- [x] Explicit private preferences save/load, validated format, atomic replacement, safe defaults; standalone settings tests passed and exact source hashes verified, build #9 passed integrated tests.
- [x] Explicit headless startup diagnostic with shared RAII instance lock and distinct failure codes; build #25 passed native regression and startup diagnostic.
- [x] In-window worker-construction failure handling, explicit catalog-to-engine selection, compact resource/removal rows and bounded progress updates; build #29 passed integrated compilation.
- [x] Source/language edit invalidates stale output; explicit NMT preference persistence with version-1 migration and 13 standalone format assertions passed (exact staged hashes); build #32 passed integrated tests, desktop pending.
- [ ] Verify startup errors and usability on target desktop; GPU offload remains session-only.
- [x] Session-local CPU threads and model retention controls compiled in build #4; target UI behavior pending. Added LLM quant and offload controls, build #6 compiled; target UI behavior pending.

- [x] Build #34 passed packaged model-free UI and worker delivery under headless Weston; limited IPv4/IPv6 trace passed. New explicit smoke is blocking when requested; HOME final-state assertion passed in build #35.

- [x] Add event-driven installed-NLLB Wayland GUI lifecycle diagnostic and extend isolated Weston script to copy only registered NLLB assets from a caller-supplied fixture after explicit terms acceptance. Shell syntax and nine mock cases passed with exact Git blob hash; build #39 passed actual GTK compilation and real diagnostic. Stronger limited socket/destination trace and disposable HOME checks apply to both paths. No ordinary-launch timers or automatic downloads.

## Phase 2 — NMT
- [x] Pin CTranslate2 v4.6.0 commit, configure CPU-only oneDNN/INT8 and native SentencePiece; Build #2 failed at CT2 linking due to globally forced AVX2; corrected build retains upstream dispatch with Zen 3 tuning; build #3 successfully compiled and installed the SDK. Application configuration failed because protobuf-lite.pc was absent; dependency preflight and explicit libprotobuf-dev added. Build #4 passed, including actual NLLB inference and AppImage packaging.
- [x] Initial model-family review of OPUS-MT, NLLB and MADLAD-400; see docs/model-candidates.md.
- [x] Development-only native Marian English→Indonesian candidate probe, pinned Git/LFS validation script and illustrative comparison; build #15 passed candidate manifest verification and native inference (5/5, chrF2 77.300, median 27.898 ms, peak RSS 117224 KiB); upstream parity and substantive evaluation pending.
- [x] Experimental pinned OPUS-MT English→Indonesian runtime adapter and model manager integration; build #17 compiled and passed offline tests, live download failed at libcurl maximum-file-size check. Build #18 passed corrected live native download interruption/resume, verification, translation and removal.
- [ ] Verify upstream tokenizer/conversion parity, reverse-direction and additional model adapters, real reference comparisons before selecting a default.
- [x] Experimental NLLB adapter: lazy model loading, exact package size/SHA-256 checks, explicit language mapping, no silent truncation, preserved line separators, bounded single-job execution, beam search and optional model smoke test.
- [x] Optional offline CLD2 automatic source detection with explicit abstention, supported-language mapping and controller integration; build #13 passed integrated detector and real auto-source NLLB smoke; multilingual accuracy evaluation pending.
- [x] Conservative token-budget-aware NLLB long-line segmentation; preserve separators, abstain on unbreakable sentences, warn about context loss; standalone planner tests passed, build #14 passed integrated segmentation and oversized-unbreakable-line rejection smoke; added real-tokenizer long-document assembly/formatting/cancellation diagnostic; build #28 passed real 816-token/two-chunk assembly and cancellation; broader quality validation pending.
- [ ] Verify tokenizer parity, broader language coverage, full language-aware sentence segmentation and accuracy benchmarks. NLLB is CC BY-NC 4.0; no permanent default selected.

- [x] Shared byte-preserving explicit Unicode line scanner for NMT and oversized LLM planner; standalone scanner regression passed locally with exact blob hashes. Build #35 passed integrated planner and native regressions; build #36 passed live Unicode separator/space cases for both NMT engines. No change to ordinary LLM prompts.

## Phase 3 — LLM
- [x] Pin llama.cpp b8100 commit, static CPU/Vulkan configuration, no server/tools/examples/common/remote inference. Build #5 successfully compiled and linked both engines.
- [x] Research Tencent HY-MT1.5-1.8B publisher model card, license, official Q4/Q6/Q8 files and hashes, supported languages and prompt. Territorial restrictions prohibit unrestricted distribution/use; no weights in CI or AppImage.
- [x] Initial TranslateGemma candidate and model-terms/template review; see docs/model-candidates.md.
- [x] Development-only TranslateGemma 4B Q4_K_M candidate manifest, bounded tokenizer-parity and CPU inference probe, authorized local processor fixture exporter and contract tests; standalone GCC 14.2/Zen 3/LTO tests passed with exact matching staged hashes, build #21 passed integrated compilation and contract tests; actual model parity pending.
- [ ] Verify pinned TranslateGemma GGUF pointer and authorized official processor provenance, execute exact prompt parity and real CPU/Vulkan inference; admit runtime only after gates pass; benchmark before choosing defaults.
- [x] Experimental HY-MT adapter: strict hash registry, special-token-safe prompt construction, on-demand mmap, bounded generation, CPU/Vulkan control, conservative GPU guard, context release and one-engine residency. Source implementation only.
- [x] Local GCC 14.2 Zen 3/LTO registry/prompt tests passed; staged hashes verified.
- [x] Bounded oversized HY-MT document segmentation using full prompt token counts, preserved separators, fresh context per segment, cancellation and output cap; complete standalone planner regressions passed with GCC 14.2/Zen 3/LTO and matching staged hashes; build #20 passed integrated CI; real HY-MT inference pending.
- [ ] Build #5 passed native compile and regression tests; eligible local CPU/Vulkan smoke tests, prompt/tokenizer parity, segmented inference, cancellation, idle and quality measurements.

- [x] Add explicit HY-MT marker and plain-token boundary guard; standalone guard assertions passed GCC 14.2/C++23/Zen 3/LTO with exact header blob hash; build #37 passed integrated compile and offline guards; actual model tokenization pending. Separate matched target lifecycle diagnostic for real generation, mid-generation cancellation, recovery, release/reload and retained idle CPU; build #37 passed CI absent-model failure check. Real authorized model and Vulkan testing remain release gates.

## Phase 4 — Model management
- [x] Native preview search with exact repository allowlist, pinned catalog, approximate sizes and license information; live test pending.
- [x] Native resumable/cancellable HTTPS download, private staging, bounded writes, SHA-256, no-replace publish, installed verification and confirmed deletion; build #6 compiled and passed offline regressions; live verification pending.
- [x] Native local GGUF picker and cancellable streaming verified import; build #9 passed offline regression tests; valid-file import and native dialog behavior pending.
- [x] Model-specific language coverage and selected-pair compatibility indicators compiled in build #9.
- [x] Strict resumed Content-Range validation and bounded integrity reads; late-cancellation commit semantics and unit regressions; build #16 passed, build #18 passed live interruption/resume (2,986,198 partial bytes), verified Marian installation/inference/removal.
- [x] Native local NLLB/Marian folder import with exact asset-set/hash verification, cancellable private staging, no-replace publication and unified file/folder picker; build #24 passed native Marian import/cancel/retranslate/removal; actual desktop picker pending.
- [x] Offline name/repository/quantization, family and selected-language filtering with stable catalog selection; standalone GCC 14.2/Zen 3/LTO regression passed (20 assertions, four matching blob hashes); build #26 passed integrated tests.
- [x] Bounded same-origin online search pagination, explicit incomplete-result reporting, standalone parser regression passed (20 assertions, GCC 14.2/Zen 3/LTO, exact staged hashes), opt-in known-repository live smoke; build #27 passed integrated tests and exact-repository live search; live multi-page still pending.
- [x] Preflight installed and partial entries together before model deletion; explicit uncertain removal after commit-point errors; build #29 passed integrated tests and live Marian lifecycle.
- [x] Partial-download byte inspection, shared GGUF bounded import verification and directory durability reporting across install paths; build #30 passed integrated tests and real Marian lifecycle.
- [x] Entire partial package preflight before network, aggregate remaining-space check, bounded installed verification and stale catalog-status invalidation; build #33 passed integrated and live lifecycle tests.
- [ ] Verify live multi-page search and on-device model-manager UX; live Marian resume passed in build #18. Explicit CI search smoke adds a broad bounded public query and requires 2–5 successfully processed pages with clean exhaustion or reported page cap; builds #40 and #41 passed five-page live search.
- [x] Download only exact registered data assets; explicit user action and license confirmation; no automatic requests or remote executable code.

## Phase 5 — Hybrid
- [x] Implement independent sequential candidates, raw alternative view, deterministic literal placeholder preference, NMT baseline otherwise, explicit one-engine fallback, cancellation and advisory ASCII number/acronym/line-break checks; local headless hybrid tests passed (exact staged hashes verified), build #7 compiled and passed regression tests; real dual-model testing pending.
- [x] Unicode decimal digit, limited signs/percent and acronym/line-break normalization; session glossary with exact NFC phrase occurrence checks for both candidates. Build #11 passed integrated Unicode and session glossary regression tests.
- [x] Explicit bounded per-language-pair dictionary save/load, private atomic writes and regressions; build #12 passed integrated CI.
- [x] Prevent placeholder-based hybrid promotion when another structural check regresses; regression added, build #16 passed.
- [x] Language-default decimal and strict grouping normalization, Unicode digits/signs/percent, opaque date/time/range comparisons; wired to controller and benchmarks; 20 standalone numeric-format cases passed locally using GCC 14.2/Zen 3/LTO with exact matching staged hashes; build #22 passed integrated tests.
- [x] Expanded bounded literal placeholder grammar, glossary non-regression guard for hybrid promotion and category-specific benchmark warning counts; standalone placeholder regression passed (22 assertions, GCC 14.2/Zen 3/LTO, matching staged hashes); build #29 passed integrated tests.
- [x] Reject Unicode-whitespace-only inputs/outputs/glossary phrases, discard partial failure/cancellation output at controller boundary and bound benchmark hypothesis scoring; build #32 passed integrated tests.
- [ ] Full locale-specific number/date parsing, name/terminology inflection, semantic checks and reference validation. Current heuristics do not estimate meaning.
- [ ] Validate model-specific post-edit capability; add selection/quality estimation only with evidence.
- [x] Implement bounded opt-in same-model NLLB round-trip diagnostic (no production ranking or output rewriting); build #32 completed 12/12 reconstructions, chrF2 77.475, three exact; no semantic claim.
- [ ] Evaluate semantic similarity and calibrate against human assessment without treating back-translation as correctness proof; initial real round-trip diagnostic passed.

- [x] Keep E/e scientific exponents attached to locale-normalized mantissas, preserve negative exponent and lexical precision, reject malformed canonical exponent tokens; 34 standalone numeric assertions passed with exact staged header/test hashes. Added integrated multilingual numeric and hybrid non-regression tests. Reuse explicit Unicode line and horizontal-space scanner for glossary parsing/line counting; add dictionary round-trip regression. Builds #40 and #41 passed integrated tests.
- [ ] Extend numeric/date parsing beyond the supported narrow grammar (including localized exponent symbols, ambiguous dates and inflected terms); no semantic correctness claim.

## Phase 6 — Evaluation
- [x] Document FLORES+ aligned evaluation protocol and multilingual directions; five project-authored smoke rows only.
- [x] Development-only offline FLORES+ v5 pinned Git/JSONL exporter with strict ID/split/language alignment, provenance and synthetic tests; five local tests passed, including 1,012-row Git/LFS fixture, exact blob hashes matched; build #19 passed synthetic exporter tests; actual gated dataset acquisition pending.
- [ ] Acquire authorized pinned external reference data and run substantive multilingual benchmarks.
- [x] Native corpus Unicode chrF2 metric, local regression tests and offline benchmark CLI; build #8 passed native benchmark smoke; substantive dataset verification pending.
- [x] Expanded 12-row project-authored English/Indonesian diagnostic reference fixture for ambiguity, negation, numbers, dates, technical terms and idiom; build #27 passed 12/12, chrF2 75.923, one structural flag; not representative.
- [x] Add opt-in long-document actual-token-budget assembly and cancellation diagnostic, five-row Japanese/German/Bokmal/Nynorsk/Arabic reference fixtures and 12 reciprocal English-direction script; shell syntax and mocked 12-direction success/failure handling passed with matching script hash; build #28 passed long-document and all 60 multilingual requests (seven flagged rows); details in benchmarks/README.md.
- [x] Review SacreBLEU 2.5.1 chrF2 formula, independent differential reference passed 136 synthetic corpora locally (exact staged hashes); build #30 also passed all 136 actual SacreBLEU 2.5.1 package comparisons.
- [x] Native single-reference corpus BLEU-4 (13a, exp smoothing, fixed order, case-sensitive) for supported Latin-script targets; shared UTF-8 decoder with chrF2, 172 local independent synthetic corpus comparisons passed with exact matching source/test Git hashes. Benchmark primary, paired hybrid/NMT and reverse diagnostic scores; build #38 passed integrated compile, all 172 BLEU and 136 chrF2 SacreBLEU 2.5.1 package parity cases.
- [ ] COMET/human error assessment, broader multilingual fixtures and language-appropriate BLEU tokenizers for Arabic/CJK if needed; SacreBLEU chrF2 parity passed 136 cases in build #30.
- [x] Benchmark supports all three modes, paired candidate scores, partial-coverage warnings and request latency/process peak RSS; added explicit NLLB/Marian runtime comparison and warm latency metric, build #19 passed.
- [x] Add paired NLLB/Marian extended-corpus diagnostic, bounded block corpus reader and explicit row-level structural flags; standalone corpus-reader regression passed with exact hashes; build #33 completed 12/12 paired rows, NLLB 75.923/390.903 ms warm median, Marian 71.980/52.579 ms; small CI corpus only.
- [ ] Run and compare measured NMT, LLM and hybrid on real aligned references and target hardware. No fabricated confidence scores or benchmarks. Build #8 illustrative NLLB en→id smoke: 5/5 rows, chrF2 83.613, zero structural flags, median 338.386 ms, peak RSS 740408 KiB on CI with 2 threads.

- [x] Add optional aligned external corpus and explicit synthetic-only network audit to matched target diagnostic wrapper; local shell mock checks passed with exact Git blob hash. Build #36 passed packaged custom-corpus id→en and synthetic inference network audit.

## Phase 7 — Performance and privacy
- [x] Explicit worker-side model release, bounded request-local NMT duplicate reuse and output bound; build #10 passed.
- [x] Add headless worker idle CPU guard and retained-NMT idle process CPU diagnostic; local headless guard and hybrid regressions passed; build #10 passed, worker 65 µs CPU / 500146 µs wall; retained NMT 6097 µs CPU / 500123 µs wall (CI, not target hardware).
- [ ] Measure CPU/GPU use, bandwidth, memory pressure, model retention, cancellation and true idle on Ryzen 7735HS/Radeon 680M.
- [x] Reduce NMT long-line planning token-string allocations using integer IDs, validate controller output bounds and cancellation after verification; build #30 passed real-tokenizer parity, long-line assembly and integrated tests.
- [x] Single-vector HY-MT prompt construction and bounded direct token-piece append; standalone GCC 14.2/Zen 3/LTO tests passed with exact hashes; build #31 passed integrated compile; licensed runtime verification pending.
- [x] Separate matched target diagnostics bundle, explicit CPU sweep/single-config benchmark and aggregate CPU time metrics; build #31 passed matched packaged NLLB diagnostic; target hardware execution pending.
- [ ] Profile CPU/Vulkan inference, quantized kernels, allocations, cache, synchronization, compiler PGO and LTO.
- [x] Initial source/CI dependency and privacy audit, bounded native model verification, NMT pre-append output cap and allocation fixes; standalone reader test passed with GCC 14.2/Zen 3/LTO, matching staged hashes; build #23 passed integrated tests.
- [ ] Audit all dependency logging, telemetry, filesystem writes and network activity. Build #34 passed the limited model-free GUI IPv4/IPv6 destination trace. Build #35 passed disposable HOME final-state check. Build #36 passed explicit matched-library synthetic NLLB inference network audit. Full dynamic acceptance still required. No continuous inference, polling or timers.
- [x] Opt-in controlled NLLB repeatability diagnostic with framed corpus fingerprints, thread-count and AVX2 comparisons; build #25 reproduced both observed scores on one Xeon runner, default 86.501 vs combined AVX2 caps 83.613; no production override.
- [ ] Validate quality regressions before accepting any numerical optimizations.

- [x] Shared allocation-free Unicode horizontal-space edge scanner (Zs plus tab) for NMT and oversized LLM document parts. Standalone scanner passed GCC 14.2 Zen 3/LTO, exact source/test blob hashes matched; Build #36 passed live NLLB/Marian and integrated planner checks.

## Phase 8 — Distribution
- [x] Foundation build #1 succeeded (run 47008033282); GUI compiled and core tests passed. New preview workflow builds pinned SDK, caches compilation, and packages an artifact; build #3 compiled the SDK but failed at application configuration. Fixed missing protobuf development dependency; SDK cache now saves immediately after successful installation, before downstream stages. Build #4 passed; preview artifact 15677293383 (10,574,042 bytes compressed). Build #5 passed; artifact 15677794064 (20,441,468 bytes compressed), build #6 passed and packaged artifact 15678044294 (20,507,366 bytes compressed); build #7 passed, including hybrid regression tests, NLLB smoke and packaging; artifact 15679756551 (20,531,834 compressed bytes); build #9 passed, artifact 15679684133 (20,533,593 compressed bytes); build #10 passed, artifact 15682500293 (20,519,878 compressed bytes); build #11 passed, artifact 15681724273 (20,582,429 compressed bytes); build #12 passed, artifact 15683087793 (20,609,510 compressed bytes); build #13 passed, artifact 15681994853 (21,862,791 compressed bytes); build #14 passed, artifact 15684715293 (21,904,527 compressed bytes); build #15 passed, artifact 15684642109 (21,904,514 compressed bytes); build #16 passed, artifact 15686076565 (21,914,241 compressed bytes); build #18 passed, artifact 15686186436 (21,858,629 compressed bytes); build #19 passed, artifact 15686314285 (21,858,630 compressed bytes); build #20 passed, artifact 15687058183 (21,835,638 compressed bytes); build #21 passed, artifact 15686969429 (21,835,640 compressed bytes); build #22 passed, artifact 15688837011 (21,860,999 compressed bytes); build #23 passed, artifact 15689733614 (21,873,225 compressed bytes); build #24 passed, artifact 15689854035 (21,836,301 compressed bytes); build #25 passed, artifact 15691301504 (21,841,246 compressed bytes); build #26 passed, artifact 15691229038 (21,858,118 compressed bytes); build #27 passed, artifact 15693271809 (21,825,473 compressed bytes); build #28 passed, artifact 15693397930 (21,823,943 compressed bytes); build #29 passed, artifact 15692679514 (21,811,047 compressed bytes); build #30 passed, artifact 15693772378 (21,847,339 compressed bytes); build #31 passed, preview artifact 15696225635 (21,844,715 compressed bytes), separate diagnostics artifact 15694949750 (14,364,277 compressed bytes); build #32 passed, preview artifact 15697251537 (21,836,548 compressed bytes), diagnostics artifact 15697486720 (14,366,817 compressed bytes); build #33 passed, preview artifact 15697443910 (21,849,037 compressed bytes), diagnostics artifact 15697561435 (14,368,547 compressed bytes).
- [x] Preview AppImage packaging script with version/hash-pinned packaging tool and runtime, no weights, inference library bundling and host GTK dependency.
- [x] Extracted AppImage AppRun startup diagnostic and unsafe-lock regression passed in build #31.
- [ ] Build #5 dual-engine packaging verified; complete runtime dependency/license audit and launch on Debian 13. NMT build #4 successfully packaged and extracted its AppImage.
- [ ] Test on Debian 13 Wayland, publish release only after verification, document installation and model setup.

## First-release acceptance gates

- [ ] Authorized real HY-MT CPU/Vulkan inference and sequential hybrid evaluation; do not claim candidate superiority without reference evidence.
- [ ] Target Debian 13 GNOME Wayland interactive acceptance, resource/idle checks and full dynamic privacy/dependency review.
- [ ] Representative aligned multilingual benchmark with provenance; confirm translation quality and compare relevant engine modes.
- [ ] Owner chooses application license; verify distribution notices and applicable model terms. Keep preview separate from production release.

Future document/OCR/subtitle/screen translation is out of initial scope.

## Consolidated first-test preview
- [x] Build #40 passed 24 native tests including exponent, glossary and hybrid regressions, real NLLB smoke, and five-page live registered search. Physical model-manager UX remains open.
- [x] Document first-test instructions in docs/first-test.md and include in matched diagnostics with all synthetic fixtures and source commit.
- [x] Implement explicit Debian 13 userspace check (clean runtime dependencies, same verified local NLLB fixture, no network during startup/inference, no GPU devices). Build #41 passed actual packaged startup and matched-library NLLB inference in Debian 13.
- [x] Consolidated preview acceptance run and review: [build #41](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47081646429) passed all selected checks, including 24 native tests, 308 reference metric parity cases, live five-page search, 60 synthetic requests across 12 reciprocal directions, long NMT document/cancel, Marian lifecycle, real packaged Wayland NLLB lifecycle, bounded network/HOME checks, and offline Debian 13 userspace NLLB. Preview artifact 15705389595 (21,855,020 compressed bytes), diagnostics 15706158393 (14,383,300 compressed bytes). Tested source commit `0c8b9f7d45f09235d75d47917c9292cfe3e7e574`. The experimental Marian candidate admission probe was not selected; HY-MT actual weights were not tested. Live search remains availability-dependent. First desktop test is the next gate, not further speculative feature expansion.
- [ ] First desktop test and outstanding release gates above. Do not expand scope merely to postpone real-device testing.

## First desktop feedback
- [x] Implement dedicated modal model selection/install window with NMT/LLM tabs, direct download, model-specific terms/size/availability hint and optional advanced search. Main translation window shows active model selections. Preserve hybrid mode and existing serialized operation, license, integrity and storage contracts. Build #42 passed packaged model-window and Swap regression.
- [x] Handle Swap for resolved auto-source and empty auto-source, explicit reversal and unsupported reversed Marian pair; abstain when nonempty automatic source is ambiguous. Add controller metadata and packaged UI regressions; build #42 passed.
- [ ] Verify new window/Swap on physical Debian GNOME, including actual model download, import picker and cancellation. Build #41 is the previous accepted baseline.

## HY-MT loading and automatic hardware selection
- [x] Identify exact pinned upstream CPU device rejection: empty list with split NONE and main_gpu=0 fails before file loading. Correct CPU main_gpu=-1, GPU main_gpu=0 for one selected integrated device. Add model-free real llama.cpp regression reproducing old failure and checking corrected path reaches file load. CI pending.
- [x] Automatic GUI acceleration with CPU-only override, device-order-independent recognized 680M/Rembrandt integrated GPU selection, bounded 0/4/8/12/16 layer heuristic using shared-memory headroom and selected verified file size, conservative known-low-host-memory refusal, single CPU fallback after recoverable Vulkan failures and session-local fallback latch. Explicit diagnostics retain layer count and support auto. No startup probe, background work, auto-download or quant change. Integrated CI and physical performance pending.
- [x] Report fixed loader error categories in memory, no retained or emitted llama.cpp log text. Show actual backend/offloaded layers on success. Standalone offload policy boundary checks passed for the initial policy header; final integrated loader and registry tests pending.
- [ ] Verify actual licensed HY-MT generation on the target CPU and automatic Vulkan configuration, and compare quality, speed and stability. No claim of real-model success from model-free tests.
