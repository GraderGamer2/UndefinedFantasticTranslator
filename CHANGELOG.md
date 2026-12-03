# Changelog

## 2026-12-03 — Batched desktop consistency, preference migration and round-trip diagnostics (unreleased)

- Build #31 passed all 21 native regressions, actual packaged startup/unsafe-lock recovery, NLLB smoke and matched separate diagnostic (chrF2 83.613 for both). AppImage artifact 15696225635 (21,844,715 compressed bytes), diagnostic artifact 15694949750 (14,364,277 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47057602490 . No target hardware or licensed HY-MT inference claim.
- Invalidate stale output, alternatives and checks on source/language edits using event-driven GTK callbacks with constant-time empty-buffer checks; preserve current output when swapping languages before invalidation. No timers or background inference.
- Explicit preferences save retains NMT choice; version 2 serialized to existing path, version 1 migrated in memory with NLLB default. Older builds cannot parse version 2; no automatic rewrite. GPU offload remains session-only. Temporary private save descriptor now close-on-exec. All 13 standalone format assertions passed GCC 14.2/C++23/O3/Zen 3/LTO with three matching staged Git hashes. Full storage/GUI regression pending.
- Reject Unicode-whitespace-only source/output/glossary phrases; controller clears partial data on failing/cancelled engine results and checks late stop after auto detection. Benchmark handles oversized hypotheses as failed/incomplete evaluation rows within its metric size bound. New integrated regressions pending.
- Development-only opt-in NLLB round-trip experiment on <=64 aligned rows and <=4096 source bytes per row, separate reconstruction chrF2, exact matches, failures and reverse request time. Interleaving affects performance comparability; no semantic accuracy, confidence, selection or output rewriting claim. Actual experiment pending. No new runtime dependencies or decoding changes.


## 2026-12-03 — Batched LLM allocation, packaged verification and target diagnostics (unreleased)

- Build #30 passed all 20 native tests, actual SacreBLEU 2.5.1 comparison on all 136 synthetic corpora, real NLLB 816-token/two-chunk assembly, token count parity and cancellation, Marian resume/import/removal and packaging. Artifact 15693772378 (21,847,339 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47054153083 . Five-row chrF2 86.501; no measured speed gain claimed.
- Reuse ordinary HY-MT prompt token count and allocate one token vector with explicit marker positions; no additional sizing call for normal input. Decode token pieces into bounded output directly, avoid temporary owning strings, reject invalid/inconsistent sizes and roll back failed large pieces. Preserve raw bytes across token boundaries and final Unicode validation; no sampling/quantization changes. Standalone bounded-piece contract passed GCC 14.2/C++23/O3/Zen 3/LTO; exact staged header/test hashes verified. Licensed HY-MT inference and integrated compilation pending.
- Add explicit extracted AppImage AppRun headless startup and unsafe lock rejection/recovery test before upload. This is not a display or target ABI test.
- Separate CI target diagnostics artifact contains stripped benchmark, matching AppImage digest, profile script and synthetic fixtures. Explicit sequential CPU sweep or single NMT/LLM/hybrid configuration using matching extracted bundled libraries and installed models; no weights/downloads, automatic tuning or runtime timers. Report aggregate process user/system CPU time, not energy. Shell syntax and mocked NMT/LLM single/sweep passed locally with exact script blob hash. CI exercises one matched bundle NLLB configuration using existing fixture. Document target manual Wayland, privacy and resource acceptance in docs/target-validation.md. Actual package execution and target hardware checks pending. No new application dependencies.


## 2026-12-03 — Batched metric validation, allocation and storage safeguards (unreleased)

- Build #29 passed all 20 native tests, extended and multilingual NLLB diagnostics, live Marian resume/import/removal and packaging. Artifact 15692679514 (21,811,047 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47052756261 . Six multilingual rows flagged, numeric/acronym categories only; not confirmed translation errors.
- Review SacreBLEU 2.5.1 reference formula and add bounded development-only native probe plus independent Python Counter differential tests. All 136 synthetic corpora passed locally with GCC 14.2/C++23/O3/Zen 3/LTO; all four exact source/script hashes matched staged blobs. Add opt-in isolated SacreBLEU 2.5.1 executable parity CI check; external package unavailable locally, actual comparison pending. No new runtime dependencies.
- Reduce NMT long-line planning allocations by counting integer token IDs rather than temporary string pieces, preserving actual decode input and settings. Real-tokenizer diagnostic now checks ID/piece counts match. Controller caps accepted output at 2 MiB and checks cancellation after structural/glossary validation, including hybrid fallback; added oversized fake-engine regressions. Actual performance and integrated verification pending.
- Report unverified partial byte counts for absent installs, reject unsafe/oversized partials, share partial-path calculation. Add metadata-only partial status regression and real interrupted Marian inspection. Sync staging directories before NMT download publish, sync parent directory after both downloads and GGUF import, preserve committed success with explicit crash-durability uncertainty on sync failure. GGUF import uses bounded exact descriptor reader and limits progress notifications to integer percentage changes. No silent model overwrite, source mutation, extra networking or new dependencies. Integrated and live tests pending.


## 2026-12-03 — Batched verification, model lifecycle and desktop improvements (unreleased)

- Build #28 passed all 19 native tests and real-model long-document assembly/cancellation (816 source tokens, two chunks, 1544 output bytes), plus 60/60 requests across 12 multilingual directions (seven structural flags). Artifact 15693397930 (21,823,943 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47051648074 . Separate illustrative scores recorded in benchmarks/README.md; no comprehensive language-quality ranking.
- Expand literal placeholder recognition with conservative printf width/precision/length and numbered arguments, simple numbered brace fields and format suffixes. Unnumbered printf order remains significant; exact named/numbered multiset comparison. Unsupported complex syntax and ambiguous text remain limitations. All 22 standalone assertions passed locally with GCC 14.2/C++23/O3/Zen 3/LTO and matching staged source/test hashes.
- Hybrid promotion may not introduce newly missing glossary entries even if it repairs placeholders; compute both glossary warning sets once, reuse for display. No semantic-ranking claim, new inference, or decoding change.
- Prevalidate both installed and partial model entries before any removal, preserve existing package when partial is unsafe, distinguish incomplete post-commit deletion from cancellation. Multi-file deletion is not atomic; same-user races outside trust boundary. Added regressions for GGUF and NMT staging.
- Benchmark counts each structural warning category separately; no private text in reports. Add direct registered model-to-engine selection, smaller resource/removal rows, finite bounded model progress and in-window initialization error for Ui construction failures after cache redirection. No automatic model installation or inference; integrated and Wayland tests pending.


## 2026-12-03 — Long-document and multilingual runtime diagnostics (unreleased)

- Build #27 passed all 19 native regression tests, live exact-repository search, original NLLB smoke (5/5, chrF2 86.501, zero structural flags), extended en→id (12/12, chrF2 75.923, one structural flag), packaging. Artifact 15693271809 (21,825,473 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47050897917 . Live multi-page search remains unverified; corpus scores are not comparable.

- Close NMT cancellation gap before model loading/reuse and after the last progress callback, returning cancellation without pending output. Add short real-model final-progress cancellation regression to existing smoke.
- Add explicit development-only NLLB long-document diagnostic using actual pinned SentencePiece tokenizer, >510-token line, exact independent-chunk assembly comparison, CRLF/whitespace, progress and context-loss warning, mid-document cancellation. No decoding changes. Opt-in CI diagnostic is nonblocking until real-model behavior is established.
- Add five project-authored aligned Japanese, German, Norwegian Bokmal/Nynorsk and Arabic reference rows and a 12-direction English↔language NLLB diagnostic script. Reports separate coverage/structural/chrF2 results; no additional weights or runtime dependencies. These fixtures are illustrative, unreviewed and not representative. Shell syntax and mocked all-12-direction success/failure handling passed locally; exact script Git blob e8840e0411ed53e613dbed579d729eda61af29eb matched. Integrated compile and actual long-document/multilingual results pending.

## 2026-12-03 — Bounded online model discovery and extended reference fixtures (unreleased)

- Build #26 passed 18 native tests, startup diagnostic, NLLB smoke (chrF2 86.501) and packaging; artifact 15691229038 (21,858,118 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47049204030 .
- Follow restricted Hub Link pagination only to the exact HTTPS model-list endpoint; no redirects, up to five pages of 100 rows, 2 MiB per page and a common 30-second transfer budget. Detect repeated URLs, unsupported headers and later-page failures; explicitly disclose incomplete search. Deduplicate exact allowlisted repository matches and stop once all are found. No new model admission or background networking.
- Add standalone pagination parser contract tests (all 20 assertions passed locally with GCC 14.2/C++23/O3/Zen 3/LTO; both exact staged hashes matched) and nonblocking opt-in live exact-repository search smoke. Actual multi-page online behavior pending.
- Add twelve project-authored English/Indonesian aligned reference rows for ambiguity, negation, localized numeric values, technical language, placeholders, idiom and temporal semantics. Opt-in diagnostic reuses existing NLLB fixture, no additional weights. No representative quality claim; integrated compile and actual expanded evaluation pending.


## 2026-12-03 — Offline catalog filters and reproducibility findings (unreleased)

- Build #25 passed 17 native regression tests, headless startup and real NLLB smoke; artifact 15691301504 (21,841,246 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47047230638 . On a single Xeon 6975P-C runner, exact fingerprints matched across default two-thread repetitions and one thread (chrF2 86.501); both combined CT2/oneDNN AVX2-capped repetitions matched one another but differed from default (83.613). This reproduces both historic scores; individual backend attribution and Ryzen results remain unverified. No inference parameter change.
- Add offline catalog text/family/directional language filters, including potential Auto source compatibility. Stable catalog indices survive filtered list position changes; hidden selection cleared, no silent switch. License and removal confirmations reset when the visible list changes. Native actions and asynchronous picker use mapped model indices. Online search remains explicit and bounded; no extra networking, model loading, dependencies, automatic admission or persistence.
- Add model-independent catalog filter regression target; all 20 assertions passed locally with GCC 14.2/C++23/O3/Zen 3/LTO, and all four local source/header blob hashes matched the staged Git tree. Integrated CI and actual Wayland behavior pending. Broader online discovery/pagination and graphical startup usability remain open.


## 2026-12-03 — Startup diagnostics and reproducibility instrumentation (unreleased)

- Build #24 passed all 16 regressions and live Marian download/resume, local import/cancel/duplicate rejection/inference/removal; artifact 15689854035 (21,836,301 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47046341922 . NLLB five-row chrF2 returned to 86.501; cause of earlier score variation remains unverified.
- Shared RAII instance lock for GUI and benchmark, validates private regular single-link owner file and distinguishes contention/unsafe/unavailable. Explicit `--check-startup` command provides fixed path-free terminal messages and exit codes before GUI initialization; no normal-launch logging, network or model loading. Creates normal storage and lock file; does not test Wayland. Added lock contract and headless diagnostic CI checks. Exact staged header/test blob hashes matched local GCC 14.2/C++23/O3/Zen 3/LTO standalone regression; test passed (exclusive contention, reacquire, unsafe permissions/hardlink/symlink/FIFO, unavailable parent).
- Optional NMT benchmark output fingerprint with length-framed success rows and failure markers. Synthetic-only repeatability script runs fresh processes with default two threads, one thread, and separate CT2/oneDNN AVX2 caps; reports comparisons without output text. No inference settings changed in app; no automatic retries or ongoing profiling. Actual comparison results and integrated tests pending.

## 2026-12-03 — Verified local NMT folder imports (unreleased)

- Build #23 passed 16 native regressions and real NLLB smoke; artifact 15689733614 (21,873,225 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47043673218 . Five-row chrF2 83.613 versus 86.501 in #22; variation cause unverified, no quality-parity claim.
- Add explicit local NLLB/Marian directory import with exact catalog asset set, bounded descriptor reads and SHA-256, private unique staging, per-file and directory sync, cancellation, atomic no-replace publish, source preservation. Post-publish directory sync failure reports installed with uncertain crash durability. No network, no new dependencies; abrupt process termination may leave staging. Existing partial downloads untouched.
- Unified native model picker selects a folder for NMT or file for GGUF, preserving explicit license confirmation and weak-window completion. Offline negative tests and live Marian cancel/import/retranslate/remove smoke reuse existing download fixture; integrated CI and actual desktop picker pending.

## 2026-12-03 — Bounded model verification and initial privacy audit (unreleased)

- Build #22 passed all 15 native regressions, real NLLB smoke and packaging; artifact 15688837011 (21,860,999 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47041874174 .
- Share a bounded Linux descriptor reader between native NMT and LLM SHA-256 verification: O_NOFOLLOW/O_NONBLOCK/O_CLOEXEC, exact size, regular file, read at most registered bytes plus EOF probe, cancellation, before/after identity/timestamp checks. No checksum caching or model precision changes. Same-user changes after verification are not prevented.
- Enforce NMT cumulative output cap before append; move prepared token vector into a one-item batch rather than copying via initializer_list, avoid repeat tokenization of memoized segmented spans. No beam/sampling changes. Added standalone reader regression covering malformed size, symlink/FIFO, growth, replacement, cancellation and multi-chunk exact read. Standalone asset-reader regression passed locally with GCC 14.2/C++23/O3/Zen 3/LTO; exact tested Git blob hashes verified. Integrated CI pending; target performance not measured.
- Initial source/CI privacy and dependency audit in docs/privacy-audit.md. Pinned llama_log_set forwards to GGML; host GTK transitively links X11 libraries but GDK remains Wayland-only. Dynamic desktop filesystem/network/idle and ABI verification remain pending. No new runtime dependencies.


## 2026-12-03 — Language-sensitive decimal verification (unreleased)

- Build #21 passed all 14 native regressions, TranslateGemma probe compilation, NLLB smoke and packaging; artifact 15686969429 (21,835,640 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47040320223 . Actual TranslateGemma weights and parity remain unverified.
- Compare strict decimal/grouping syntax under explicit source/target language-default profiles with exact strings, no floating-point loss. Unicode digits, fullwidth punctuation, adjacent signs, Arabic symbols and spaced percentages; preserve leading/fractional zeros. Opaque punctuation-bearing strings for date/time/range/malformed formats. Conservative limitations: no full locale database, scientific notation, spelled numbers, reordered associations or semantic guarantee.
- Wire language-aware checks through single/hybrid controller and benchmark probes; retain existing two-argument digit-run API for unspecified languages. Numeric regressions prevent placeholder-based hybrid promotion. No output rewriting, extra inference or runtime dependencies. New structural-flag counts are not directly comparable to older runs. All 20 standalone numeric-format cases passed locally with GCC 14.2/C++23/O3/Zen 3/LTO; exact tested header/test blob hashes matched. GLib development headers unavailable locally; integrated scanner/controller/benchmark tests pending.

## 2026-12-03 — TranslateGemma candidate admission gate (unreleased)

- Build #20 passed integrated HY-MT long-document compilation, all regressions and NLLB smoke; artifact 15687058183 (21,835,638 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47039353549 . Real licensed HY-MT inference remains pending.
- Add development-only exact-size/SHA-256 TranslateGemma 4B Q4_K_M candidate probe, Gemma 3 metadata validation, safe literal/control prompt tokenization comparison, mandatory original processor fixture token-ID parity, optional bounded CPU-only greedy inference and aggregate illustrative metrics. Candidate is not runtime registered; no downloads or weights in CI. Original gated template and pinned raw candidate pointer unavailable during research; current publisher pointer and upload revision recorded, official parity unverified.
- Add local-only official processor fixture exporter using existing development Transformers/PyTorch installation, no remote code or model weights, and model-independent candidate contract tests. Standalone contract tests passed locally using GCC 14.2/C++23/O3/Zen 3/LTO, with exact header/test blob hashes verified. Snapshot provenance must be verified independently; header is caller attestation. New integrated compilation pending. No extra AppImage dependencies.

## 2026-12-03 — Bounded long-text HY-MT translation (unreleased)

- Build #19 passed native compilation, synthetic reference-export regression and NLLB smoke, artifact 15686314285 (21,858,630 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47037815900 .
- HY-MT accepts up to the controller's 128 KiB UTF-8 bound, counts actual complete prompt tokens including three control markers, preserves the original whole prompt when it fits 2,560 tokens. Oversized documents are fully planned into line/sentence groups before decode, cap 256 translated parts, preserve CR/LF and surrounding spaces/tabs, reject unbreakable input. Fresh context/sampler per segment with one resident weight set, fixed existing sampling and 1,536-token generation budget; 2 MiB cumulative output bound, cancellation and no partial output. Context loss warning. No new dependencies.
- Added standalone document planner regressions and missing-model size/cancellation cases. Complete sentence/document planner tests passed locally with GCC 14.2, C++23, O3, Zen 3 and LTO; exact header/test Git blob hashes verified. Actual licensed HY-MT inference, segmented translation quality and native integrated compilation remain pending.

## 2026-12-03 — Aligned multilingual benchmark preparation (unreleased)

- Build #18 passed all 13 offline tests, real NLLB smoke, native Marian interrupted transfer (2,986,198 retained partial bytes), exact resume/integrity verification, inference and removal, and AppImage packaging. Artifact 15686186436 (21,858,629 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47035821838 .
- Add development-only standard-library Python exporter for authorized local FLORES+ v5 JSONL Git checkouts: immutable full commit, bounded Git blobs and verified local LFS payloads, explicit split/language/script/variant and 1012-row validation, unique ID alignment, private new output directory and provenance manifest. No automatic network, credentials, dataset publication or app runtime dependency. Gated data not acquired; real external benchmark remains pending.
- Add synthetic exporter regressions to CI. All five local Python tests passed, including full synthetic 1,012-row pinned Git/LFS export, ID alignment, corruption and overwrite refusal; exact exporter and test blob hashes verified. Extend native benchmark with explicit NLLB/Marian selection and warm median excluding first request; same runtime path/measurement for both models, original CLI remains compatible. Integrated compile/test pending.


## 2026-12-03 — Redirect-safe model transfer and live resume regression (unreleased)

- Build #17 failed only at the new live Marian runtime/model-manager smoke: libcurl returned "Maximum file size exceeded". Compilation, all 13 offline CTest cases, real NLLB smoke and benchmark succeeded; packaging was skipped. https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47035004478 .
- Likely redirect Content-Length exceeded the tiny registered asset cap (asset not identified by original diagnostic). Locally reproduced the failure mechanism using libcurl 8.10.1 and a loopback HTTP fixture: a 512-byte 302 redirect body followed by a 223-byte final asset returns exit 63 with a 223-byte max-file-size option; without it, retrieval succeeds with exactly 223 bytes. This is a controlled reproduction, not verification against Hugging Face. Replace CURLOPT_MAXFILESIZE_LARGE in model download with the existing hard cumulative final-body write limit; explicitly flag overflow and roll back newly written bytes. HTTPS-only redirects, exact length/SHA-256 and final status/Content-Range validation remain mandatory. Asset-specific error context and HTTP status added without logging signed URLs.
- Extend explicit live Marian smoke to cancel during weight download, assert verified-size metadata and nonempty incomplete weight staging, resume through native manager, verify installation, run translation, reject unsupported pairs, release and remove. CI verification pending. No new dependency or inference parameter changes.


## 2026-12-03 — Experimental OPUS-MT runtime (unreleased)

- Build #16 passed all 13 CTest tests and real NLLB smoke; artifact 15686076565 (21,914,241 compressed bytes). https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47034328070 .
- Add exact five-asset pinned Marian manifest from successful build #15, dedicated model manager download/verify/remove, and separate explicit NMT model choice. NLLB remains default; OPUS-MT only English→Indonesian, no automatic NMT model switch; existing explicit hybrid incomplete-candidate fallback remains. GGUF import refuses directory models.
- Share CT2 INT8 runtime and bounded line/segment processing, separate source and target tokenizers, explicit EOS without NLLB language tags; unload on model/thread change, retain at most one NMT model. Hybrid uses chosen NMT adapter and rejects unsupported pairs before inference. No new dependencies.
- New optional real runtime CI test downloads the verified model via native manager, checks inference, unsupported pair, switch refusal without NLLB, release and removal. Integrated tests pending; upstream tokenizer parity and substantive accuracy remain unverified.

## 2026-12-03 — Resume and cancellation correctness (unreleased)

- Build #15 passed: https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47033784862 . Candidate Marian pinned manifest and actual native inference verified, 5/5 rows, zero structural flags, chrF2 77.300, median 27.898 ms, peak RSS 117224 KiB. Same-run NLLB chrF2 86.501, median 335.095 ms, peak RSS 745376 KiB. Five illustrative rows only, not comparable target-device performance or comprehensive quality. Full exact manifest and methodology caveats in docs/model-candidates.md. Artifact 15684642109 (21,904,514 compressed bytes).

- Validate final resumed HTTP Content-Range with exact registered start/end/total and unique header; roll back bytes appended during an invalid response. Retain full SHA-256/size validation; bound integrity reads against initial file length, including concurrent file growth.
- Worker no longer overwrites completed operations after their commit point with late cancellation. Explicit pre-start cancellation retained; individual operations own their cancellation semantics. A committed model download ignores errors from its final progress notification.
- Reject unknown translation modes. Hybrid promotes a placeholder-preserving LLM result only when existing number/acronym/line-break checks do not regress.
- Added independent range parser and worker/hybrid regressions. The 11 range-parser cases passed locally with GCC 14.2/C++23/O3/Zen 3/LTO; both exact source hashes match the staged files. Actual live HTTPS resume and integrated regression verification pending. No runtime dependency added.


## 2026-12-03 — Native Marian candidate admission probe (unreleased)

- Build #14 passed integrated compilation, segmentation regression, real NLLB smoke and packaging. Artifact 15684715293 (21,904,527 compressed bytes): https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47032109372 .
- Added development-only native INT8 Marian probe for a pinned English→Indonesian OPUS-MT candidate. Distinct source and target SentencePiece tokenizers, explicit EOS for candidate config, beam 4, bounded decode and strict output validation. Reports aggregate chrF2, coverage, structural flags, median latency and peak RSS on the illustrative five-row references. No automatic runtime admission.
- Added opt-in fetch/probe script: retrieves pinned Git metadata without checkout, extracts exact config/vocabulary, verifies known publisher model/tokenizer SHA-256 values against pinned LFS pointers and checks downloaded lengths/hashes. Prints exact candidate manifest and cleans staging. No weights in AppImage or CI artifacts. Candidate CI step nonblocking for stable preview; inspect outcome separately. Pinned pointer retrieval and actual candidate inference not yet verified; upstream normalization, decoder-start and tokenizer parity remain unresolved.


## 2026-12-03 — Token-budget-aware NMT segmentation and model review (unreleased)

- Build #13 passed: https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47031034165 ; integrated detector regressions and actual NLLB auto-source translation smoke passed. Artifact 15681994853 (21,862,791 compressed bytes).
- For NLLB lines exceeding 510 body pieces, plan conservative sentence-boundary chunks with exact SentencePiece count checks; keep the longest fitting adjacent group, cap boundaries/chunks, preserve whitespace, reject unbreakable sentences without partial results. Existing fitting lines and beam size unchanged. Warn about context loss; no LLM segmentation or full language-aware parser yet.
- Added pure segmentation regression cases; GCC 14.2 C++23/O3/Zen 3/LTO planner tests passed locally, exact header/test blob hashes verified. Added actual-model oversized unbreakable-line rejection smoke. Integrated NMT compilation and real successful segmented translation verification pending.
- Document OPUS-MT, MADLAD-400 and TranslateGemma compatibility and licensing leads, strict admission gates, and memory/quality evaluation requirements in docs/model-candidates.md. No new model artifact admitted; exact conversion provenance, prompt parity and real measurements remain pending.

## 2026-12-03 — Offline source-language detection (unreleased)

- Build #12 passed: https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47029129098 . Dictionaries and event-driven progress compiled; integrated regressions, real NLLB smoke and packaging succeeded. Artifact 15683087793 (20,609,510 compressed bytes).
- Add optional native CLD2 source identification, enabled in CI. Bounded valid UTF-8 input, minimum 20 Unicode letters, conservative detector reliability and dominant-language coverage thresholds. Abstain on short, mixed or unsupported text; require explicit Norwegian variety and glossary language pair. No network, polling or separate model download. Source code shown in warnings; hybrid uses one resolved language for both engines.
- Bundle libcld2 and its distro copyright notice in preview AppImage when linked. Native tests cover representative English/Indonesian detection, unsupported/ambiguous input, controller resolution and cancellation. Added actual NLLB auto-source smoke in the opt-in model test. Local compilation not performed (CLD2/GTK development dependencies unavailable in this environment). CI pending; thresholds uncalibrated and substantive detection accuracy tests pending. No claims of full mixed-language detection.


## 2026-12-03 — Explicit dictionaries and translation progress (unreleased)

- Verified [build #11](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47026806319): integrated CI passed including Unicode checks and session glossary, NLLB smoke/benchmark and AppImage packaging. Artifact 15681724273 (20,582,429 compressed bytes).
- Reuse private bounded file I/O and atomic owner-only writes for preferences and explicit language-pair dictionaries. Only known distinct language codes are accepted, validated glossary text at most 8 KiB. Explicit load/save-replace, save empty to clear, session entries cleared when pair changes. No automatic persistence or translation history. Added round-trip, pair isolation, invalid text/path and symlink regression tests.
- Wire existing controller progress callbacks to GTK via bounded increasing integer work-budget events, weak window references and job IDs; no timers. NMT source position, LLM generation budget and hybrid weighted budget are not time estimates. No inference parameter changes.
- Integrated compile/test and actual desktop interaction remain pending; no local test claim for this change.


## 2026-12-03 — Unicode verification and session glossary (unreleased)

- Build #10 passed: https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47026145306 . Artifact 15682500293 (20,519,878 compressed bytes). Real repeated-line regression, worker idle guard, NLLB inference and benchmark passed. CI worker idle: 65 µs CPU / 500146 µs wall; retained NLLB idle: 6097 µs CPU / 500123 µs wall. Illustrative 5-row NLLB chrF2 unchanged at 83.613; median 387.349 ms on shared CI, not a speed comparison or target-device measurement.

- Explicitly use existing GLib Unicode tables in the core for decimal digit normalization, limited sign/percent preservation, NFC acronym matching and Unicode line separators. Source and returned translation UTF-8 validated; empty or invalid single-engine output rejected. No model decoding changes.
- Added bounded session-only glossary with exact case-sensitive NFC source/target substring occurrence checks, per-candidate advisory warnings and no output rewriting or ranking. No persistence or additional inference. Clear/Swap remove session terms.
- Added multilingual unit tests for Arabic-Indic/fullwidth digits, signs, percent, canonical equivalence, line separators, invalid UTF-8 and glossary parsing/occurrences; hybrid candidate-specific warning regression. Added cased/uncased script boundary handling for acronyms next to Japanese/Chinese text. Local native verification blocked by missing GLib development headers; full compilation and regressions pending CI. Locale numeric punctuation, spelled-out numbers, inflections and semantic equivalence are not solved.

## 2026-12-03 — Request-local reuse and idle resource controls (unreleased)

- Verified build #9 (https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47023786787): native local import and preferences compiled, all CI regressions and real NLLB smoke/benchmark passed, AppImage packaged. Artifact 15679684133 (20,533,593 compressed bytes); actual GTK file picker and valid GGUF import unverified.
- NMT keeps a bounded request-local map of identical independent line bodies, up to 64 entries and 256 KiB decoded bytes. Preserve original whitespace and separators; no history or cross-request cache. Keep beam size 4, explicitly sampling_topk=1 (pinned CT2 header default), no quantization or numerical changes. Reserve output capacity; reject output above 2 MiB without partial results. Check input length before UTF-8 validation.
- Added explicit Release models control, serialized through the worker, leaving displayed translations and disk assets intact. Centralized model unload; skip already-cancelled queued operations. No periodic unload timer.
- Added headless idle CPU guard (500 ms observation; broad 100 ms CPU limit for busy-loop regression only), retained-NMT idle process diagnostic, repeated-line/whitespace real-model regression, and controller release regression. Local GCC 14.2 C++23/O3/Zen 3/LTO idle and hybrid regressions passed; six exact source/header/test hashes verified. Three headless observations: 430, 50 and 46 microseconds process CPU over approximately 500 ms each. No target GUI/backend/GPU inference or power measurement. Integrated CI verification pending; no claim of device power savings or real speedup until measured.

## 2026-12-03 — Local import and explicit preferences (unreleased)

- Build #8 succeeded: https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47022791491 . Artifact 15680552712 (20,531,842 compressed bytes). NLLB five-row illustrative en→id smoke benchmark: chrF2 83.613, 5/5 rows, zero structural flags, first request 3295.953 ms, median 338.386 ms, total 4609.661 ms, peak RSS 740408 KiB, two CPU threads on CI. Not representative model quality or target hardware performance.
- Added native GTK4 file dialog (GTK 4.10 API), explicit local GGUF import with size/hash validation, bounded cancellable copy, owner-private temporary file and no-replace publication. Original source unchanged. Fixed available disk check order after corrupt full-length partial reset. No arbitrary model acceptance.
- Explicit private versioned preferences save/load, atomic replacement and range checks, no stored translation content, search history or license confirmations. GPU offloading resets to CPU each startup. Added settings and invalid/cancelled import tests. Added event-driven model language coverage and selected-pair compatibility indicators. Standalone settings tests (default, round-trip, replacement, invalid values, malformed file, symlink refusal) passed with GCC 14.2 C++23/O3/Zen 3/LTO; staged settings source/header hashes exactly match the tested files. The standalone test uses a temporary private Config directory; integrated CTest and native file dialog/actual valid model import still pending.

## 2026-12-03 — Offline reference-based evaluation (unreleased)

- Verified build #7 (https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47021837448): hybrid preview compiled, regression tests and NLLB real-model smoke passed, AppImage packaged. Actual HY-MT and hybrid inference remain unverified.
- Added native Unicode corpus chrF2 metric with per-segment clipped n-gram counts, whitespace removal, case sensitivity, effective order and beta 2. No semantic confidence claim. Added strict UTF-8 and metric regression cases; cross-checked the effective-order formula and zero-reference-order handling against SacreBLEU's upstream implementation. Local GCC 14.2 C++23/O3/Zen 3/LTO metric tests passed. Full executable and SacreBLEU parity tests remain pending.
- Added optional development benchmark executable for aligned source/reference text and all three modes. Reports coverage, incomplete hybrid failures, paired scores, structural flags, latency and process peak RSS; no persistent report or automatic networking. Not bundled in AppImage.
- Added five project-authored English/Indonesian smoke rows and FLORES+ evaluation protocol. CI opt-in NLLB smoke now exercises benchmark path, with no arbitrary quality threshold. No new measured model quality claimed; external reference alignment, SacreBLEU parity, BLEU/COMET/human assessment and device benchmarks pending.

## 2026-12-03 — Hybrid candidate comparison preview (unreleased)

- Implemented independent NMT and LLM requests with shared original input, explicit language intersection, sequential one-engine residency and forced unload after each hybrid candidate. Both raw outputs are exposed in the GTK frontend; no automatic LLM post-editing.
- NMT is the baseline unless only the LLM preserves the detected literal placeholders. One-engine failure yields an explicitly incomplete result; both failed returns an error; cancellation discards candidates. No numerical confidence or claim of semantic superiority.
- All modes receive limited advisory checks for simple named/printf placeholders, ASCII digit runs, uppercase ASCII acronym tokens and line-break counts. These do not normalize locales or recognize arbitrary names, terminology, dates, semantics or all template grammars. Preserve raw output; warnings are session-only.
- Added headless hybrid regressions for independent requests, residency, unsupported pairs, selection, structural checks, fallback, exceptions and cancellation. Local GCC 14.2 C++23, Zen 3, O3 and LTO hybrid regression executable passed; all five staged source/header/test blob hashes match the exact locally compiled files. Integrated GUI and real dual-model tests remain pending. Build #6 completed successfully before this change was committed: model management compiled, offline tests and real NLLB smoke passed, artifact 15678044294 (20,507,366 compressed bytes). Live download/resume and real HY-MT inference remain unverified. Added explicit regression for printf argument order, second-engine cancellation and exact agreement.

## 2026-12-03 — Native model management preview (unreleased)

- Verified [build #5](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47018915337): both engines compiled, CTranslate2 cache hit, all regression tests and NLLB real-model smoke passed, AppImage packaged. Artifact 15677794064 is 20,441,468 bytes compressed. HY-MT real inference and device Vulkan testing remain unverified.
- Added optional native libcurl Hugging Face search limited to exact registered repositories, explicit model selection, license links and affirmative confirmation. No startup networking, no auth tokens or remote code.
- Centralized NLLB asset digests between inference and model manager; reuse HY-MT registry. Download pinned data only using HTTPS, bounded writes, resumable private staging, cooperative cancellation, SHA-256 and atomic no-replace install. Added exact published GGUF byte sizes from the pinned Git LFS pointer files and check them both during inference and download; progress is byte-based. Check available disk space before each transfer.
- Extended single blocking worker with serialized operations; native GTK model management controls, cancel, bounded progress events, verification and confirmed removal. Removal unloads resident engines; nonrecursive known-file deletion rejects unexpected entries. Model operations never write translation history. No idle polling.
- Added offline regression tests for unaccepted license, invalid index, pre-cancellation, corrupt install, removal and symlink rejection (including partial-file symlinks before network access). Updated the LLM invalid-size test for strict byte lengths. The local GCC 14.2 C++23 Zen 3/O3/LTO registry and exact-size tests passed; both staged Git blobs matched the tested files. New compile and actual search/download/resume behavior are pending CI and local validation. Native picker import, pagination and full language filtering remain pending. Added a process-lifetime private instance lock to prevent concurrent app instances racing removal/inference, and a serialized custom-operation regression test. Host libcurl/TLS is required; target dependency audit pending.

## 2026-12-03 — Experimental translation LLM backend (unreleased)

- Verified [build #4](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47016909538): CTranslate2 SDK, GUI, core/missing-model tests, real NLLB smoke, packaging and artifact upload succeeded. Artifact 15677293383 is 10,574,042 compressed bytes including checksum; target desktop launch not verified.
- Added optional pinned llama.cpp b8100 CPU/Vulkan adapter for publisher-provided HY-MT1.5-1.8B Q4_K_M, Q6_K and Q8_0 GGUF. Registry verifies SHA-256, explicit language coverage, and model-specific Chinese/non-Chinese prompts. Norwegian is excluded from HY-MT, remains available in NMT. No general-purpose model support.
- Added lazy model loading, mmap, bounded input/output, publisher sampling settings with fixed seed, cancellation checks between batches/tokens, no partial result on generation failure, short-lived context/KV cache, session-local quantization and GPU layers (0–16; default 0). Restrict offload to recognized Radeon 680M/Rembrandt Vulkan0 with conservative reported-memory guard. Unload the inactive backend before switching to avoid simultaneous model residency.
- Pinned source checkout and native static CPU/Vulkan build, no server/tools/examples/common/remote inference, no production Vulkan validation or model downloads. Include llama.cpp license in AppImage. Added registry and missing/corrupt model tests; CI compilation and actual LLM inference are not yet verified.
- Local registry/prompt regression test compiled and passed under GCC 14.2 with C++23, Zen 3, O3 and LTO. Both staged Git blob hashes match the tested files. Reviewed pinned llama.cpp header, native example and hunyuan-dense architecture support; actual library/GUI compilation and inference still pending. Added controller residency-switch regression (awaits CI).
- Tencent model license excludes EU/UK/South Korea; no model weights are bundled or acquired in CI. Local testing requires a user in a permitted territory to review and accept the terms. TranslateGemma and other families remain pending. No LLM quality, GPU performance or power measurements claimed. Hybrid remains pending.

## 2026-12-03 — SentencePiece dependency and SDK cache correction (unreleased)

- Inspected build #3 (https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47011273823): CTranslate2 compiled and installed successfully with upstream ISA dispatch. CMake failed at pkg-config because sentencepiece requires protobuf-lite and protobuf-lite.pc was unavailable.
- Added libprotobuf-dev to Ubuntu 24.04 CI and local build instructions (https://packages.ubuntu.com/noble/amd64/libprotobuf-dev/filelist). Check required pkg-config modules immediately after installing dependencies, before the expensive SDK build.
- Extracted the unchanged CT2 build recipe into scripts/build-ct2.sh; cache key now depends on the pinned SDK revision, runner architecture and recipe, not unrelated workflow edits. Save the successfully installed SDK immediately rather than waiting for downstream build/test/package success. The previous failed workflow skipped the cache save; expect one cold build.
- Bundle protobuf-lite and its distro copyright notice if linked, preventing a host ABI mismatch; retain existing inference library and license checks.
- No inference algorithm, CPU dispatch or application Zen 3 optimization was altered. The new build, real-model smoke test and AppImage are still pending verification.

## 2026-12-03 — CPU dispatch build correction and inference controls (unreleased)

- Inspected failed preview build #2 (https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47009464788). The CTranslate2 linker reported multiple definitions of AVX2 kernels in baseline, AVX and AVX2 objects. Global `-march=znver3` activated AVX2 macros in all those translation units, conflicting with upstream ISA-specific compilation.
- Preserve upstream CTranslate2 CPU dispatch explicitly and use `-mtune=znver3` without a global `-march` for that dependency. The application still targets Zen 3 with LTO. Bumped the compiled SDK cache key; keep oneDNN and INT8. Do not disable runtime dispatch or suppress duplicate symbols.
- Added session-local CPU thread controls (1–16, default 8) and model retention checkbox to the GUI; both disabled during inference through the existing controls container. Unchecking unloads the model after the next translation; no idle timer, no persisted history or settings yet.
- Confirmed build #2 installed the expected Ubuntu 24.04 oneDNN and SentencePiece packages. Application compilation, real-model tests and packaging did not run due to the linker failure. New run explicitly opts into the same real-model test, with verification still pending.

## 2026-12-03 — Experimental NMT and native preview build (unreleased)

- Verified prior foundation CI build #1 succeeded: https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47008033282.
- Implemented experimental NLLB-200 CPU INT8 adapter using pinned CTranslate2 v4.6.0, oneDNN and SentencePiece. Restricts loading to the explicitly registered four-file model package with published sizes and hashes. Uses lazy loading, reusable retained model, beam search, explicit source/target language mapping and refuses silent truncation/incomplete results.
- Connected GUI translation to the blocking worker, marshaled completion to the GTK main context, enabled cooperative cancel and deferred close; disabled input controls during translation. Set passive OpenMP wait policy and quiet CT2/oneDNN runtime configuration. No measured speed or idle-power improvement yet.
- Added explicit, noncommercial-license-acknowledged model setup script; no app-initiated downloads or Python. Added missing-model regression and optional real-model smoke test.
- Reworked CI to use a pinned standard Ubuntu 24.04 build baseline, compiled CT2 SDK cache, application ccache, hash-pinned AppImage packager/runtime and downloadable preview artifact. No weights bundled, no public release.
- New native dependencies, real-model inference, AppImage packaging, and GTK lifecycle behavior are not verified locally (sandbox has no network/GTK/CT2/SentencePiece headers). The subsequent CI run is the initial compilation gate. The first preview commit opts into the real-model smoke test using [nmt-smoke]; subsequent push builds avoid the 630 MB transfer unless explicitly opted in. Accuracy, multilingual tokenizer parity, target GNOME/Wayland launch, power and filesystem audit, license review and full distribution remain pending.

## 2026-12-03 — Initial foundation (unreleased)

- Established repository and preserved full development handoff in AGENTS.md.
- Added C++23 core, engine contract, request/result/capability/resource types, and single-job cancellation-aware worker.
- Added owner-private storage directories and environment redirection for XDG, temporary downloads, Mesa and Hugging Face caches. No translation history, inference, or network code.
- Added native GTK4 Wayland graphical shell; language and mode selections do not imply model availability. Translation attempts fail explicitly until engines exist. Cancel is disabled until worker/UI integration.
- Added CMake Zen 3 flags, release IPO/LTO, section collection, tests, and a manual/push CI build definition.
- Added roadmap, architecture, README and pending-license notice.

### Verification
- Debian 13 development sandbox, GCC 14.2: core and test sources compiled with C++23, Zen 3, O3, LTO, visibility and linker section collection; 30 consecutive test iterations passed.
- Headless CMake/Ninja release build (UFT_BUILD_GUI=OFF) succeeded; CTest core_contracts passed (1/1). The staged Git blobs for core, tests and CMake matched the locally tested files exactly.
- GUI not compiled locally: GTK4 development headers absent. CI and actual GNOME/Wayland launch are unverified at time of this entry.
- Idle worker uses a blocking condition-variable wait; no measured desktop wakeup, power, GPU or translation quality results.
- No inference engines, real translation, AppImage, settings persistence, model registry or downloads yet. No release published.
