# Foundation architecture

The C++ core is toolkit-independent. Engine defines the common inference contract, including capability reporting, load/unload, resources, progress and cancellation. Controller dispatches requests to the requested backend; hybrid currently fails explicitly. Worker serializes one job, sleeps on a condition variable and requests cooperative cancellation. Real engines must check the stop token. A GUI completion must be marshaled to the GTK main context and must not destroy its worker from the worker thread.

GTK4's C API is used because correct bidirectional text, shaping, IME and Wayland clipboard integration require mature implementations. It is a native toolkit, not Electron/browser infrastructure. GDK is restricted to Wayland at runtime; the system GTK library may still contain unused X11 code. Revisit footprint and dependency cost after measurement rather than attempting to reimplement Unicode text editing prematurely. Toolkit animations and cursor blink are disabled; no app polling or periodic timers are present. Library/compositor idle activity must be measured.

At the original foundation milestone, the GUI was a shell without engines. The following preview section supersedes the original synchronous validation path. Language labels are UI choices, not a compatibility claim.

Storage uses owner-only directories and rejects symlink/non-private directories. XDG caches, config, data, state and temporary paths are redirected process-locally before toolkit initialization. XDG_RUNTIME_DIR is left intact for Wayland. Environment redirects are not a filesystem sandbox; later audit all runtime opens/writes (including library font and shader caches). Initialization fails closed with a nonzero status; a user-friendly safe startup error is pending. No app network code or persistent logging exists.

Initial upstream references:
- [GTK Wayland backend](https://docs.gtk.org/gtk4/wayland.html), [GTK runtime configuration](https://docs.gtk.org/gtk4/running.html).
- [CMake CheckIPOSupported](https://cmake.org/cmake/help/latest/module/CheckIPOSupported.html).
- [CTranslate2 installation](https://github.com/OpenNMT/CTranslate2/blob/master/docs/installation.md), [quantization](https://github.com/OpenNMT/CTranslate2/blob/master/docs/quantization.md). CPU oneDNN/INT8 are candidates, not integrated dependencies.
- [llama.cpp](https://github.com/ggml-org/llama.cpp): future integration must pin an audited revision and verify Vulkan and model-specific templates.


## Experimental NMT preview

The worker now schedules UI results with a GLib idle source only when a job completes; no polling. The close request cancels and defers destruction until completion. One NLLB model is loaded on demand, verified via streaming SHA-256, retained across translations, and uses CPU INT8, one replica, eight threads by default, passive OpenMP waits and deterministic beam search. Cancellation during native beam search/model loading is cooperative at operation boundaries; no fake instantaneous cancellation. Model runtime and GUI changes have not yet been tested on the target desktop.

NLLB tokenization uses the non-legacy source language prefix and EOS, matching the [current tokenizer contract](https://huggingface.co/docs/transformers/v4.57.0/model_doc/nllb) and [CTranslate2 NLLB guide](https://opennmt.net/CTranslate2/guides/transformers.html#nllb). Output has the forced target prefix and EOS removed before SentencePiece decoding. Line separators and surrounding ASCII spaces are preserved. This adapter does not claim exact formatting, semantic equivalence or context preservation; reject oversize lines instead of truncating. Tokenizer parity and multilingual accuracy are acceptance gates. Only an exact four-file registered model package from [pinned manifest](https://huggingface.co/osa911/nllb-200-distilled-600M-ct2-int8/blob/46858753dbaf8eb5e21bb6f0037c3b90851e090a/manifest.json) is accepted; a hash does not establish trust or model correctness. The optional explicit download script is separate from the app.

AppImage preview uses host GTK4/Wayland and graphics libraries, bundles CT2/oneDNN/SentencePiece, and is intentionally built on Ubuntu 24.04 for an older userspace baseline than Debian 13. Package tools/runtime are pinned by SHA-256; verification of license completeness and target runtime is pending. No release until tests and owner license decision.

## Dependency-specific optimization and resource controls

CTranslate2 v4.6.0's [CMake build](https://github.com/OpenNMT/CTranslate2/blob/v4.6.0/CMakeLists.txt) compiles separate baseline, AVX, AVX2 and AVX512 kernel objects. A global `-march=znver3` caused duplicate AVX2 symbols in build #2. The SDK now uses `-mtune=znver3` with `ENABLE_CPU_DISPATCH=ON`; it selects the supported AVX2 path on Zen 3 at runtime. Application targets still use explicit Zen 3 ISA and LTO. Do not introduce global AVX flags in the SDK build. This is a correctness fix, not a measured speed improvement.

The GUI exposes CPU threads (1–16, default 8) and model retention for subsequent requests. The controls are session-local; disabling retention unloads after the next completed or cancelled operation, rather than periodically checking or unloading during active inference. Actual idle and memory performance still require device measurements.

## Build dependency preflight and SDK cache

Build #3 confirmed CPU-dispatched CT2 compilation; application configuration failed on the missing protobuf-lite pkg-config dependency. Ubuntu 24.04 supplies it in libprotobuf-dev. CI validates pkg-config dependencies before compiling CT2. The isolated SDK recipe is keyed by its content and pinned upstream revision; explicit restore/save preserves a successful SDK installation even if a later application test or packaging stage fails. Packaging additionally bundles the protobuf-lite ABI if linked, with its package copyright notice. Full AppImage runtime verification remains pending.


## Experimental LLM backend

Build #4 verified the NMT pipeline including real-model smoke and AppImage packaging. The next development preview compiles llama.cpp at b8100 (commit c0d04303400e64a798506e3f2342940ae268db15), with static CPU/Vulkan backends, no tools/server/examples/common or dynamic backend loading. GGML_NATIVE is off so runner hardware cannot select incompatible instructions; AVX2/FMA/F16C/BMI2 are explicit. Application LTO remains enabled; third-party LTO/PGO and GPU kernel tuning await profiling.

HY-MT registry is restricted to exact publisher GGUF hashes and supported explicit languages. Source text is tokenized with special-token recognition disabled separately from trusted model markers; model weights are mmap-loaded lazily. Each request allocates bounded context and frees it after completion, retaining only model weights if enabled. One worker serializes inference and unloads the other backend before switching. CPU abort callback and operation-boundary checks enable cooperative cancellation; Vulkan dispatch itself may not be interruptible. CPU default, manual 0–16 GPU layer range, AMD Radeon 680M/Rembrandt Vulkan0 recognition, conservative memory check. No claim that the guard guarantees safety; actual hardware validation pending.

Publisher references: https://huggingface.co/tencent/HY-MT1.5-1.8B-GGUF/blob/0d49e6cb9e01f6c0896186fc3c6f261cac94f9dd/README.md and https://huggingface.co/tencent/HY-MT1.5-1.8B/blob/main/License.txt. Model license restricts territory, distribution and uses; application code does not bundle or download weights. The model is optional, no Tencent endorsement. Real-model CI test is intentionally absent until runner jurisdiction/terms are verified. Model-specific quality testing and approval of broader families remain necessary.


## Native model management preview

The model catalog centralizes the NLLB manifest and existing HY-MT registry. An explicitly submitted worker operation uses the same single-job scheduling as inference. Search sends only the query to Hugging Face's public API and intersects returned repository IDs with a fixed allowlist; discovery is limited to the first 100 results and does not trust remote tags. No automatic discovery or auto-install. Download uses HTTPS-only libcurl redirects, TLS verification, bounded streaming writes, stop callbacks, private non-symlink staging files and a model-manager flock. Pinned revision and SHA-256 are checked before Linux renameat2(RENAME_NOREPLACE) publication. Existing installations are never overwritten. Failed transfers retain partials; refused ranges or bad complete checksums reset staging only. NLLB and HY-MT both check every required byte length and digest. GGUF exact lengths are taken from the pinned publisher Git LFS pointers. Progress is event-driven, byte-based and bounded to integer percent changes; a completed transfer still requires verification before installation. Removal unloads both engines on the worker and requires an explicit UI confirmation, only deleting registered files and never recursively walking unknown directories. The model-manager lock serializes management operations; a private process-lifetime instance lock prevents concurrent application instances. Neither is a sandbox against another process running as the same UID; external manual model changes must not occur during inference. No network or hash scan occurs at idle. Local import picker and live transfer validation remain pending.

References: https://huggingface.co/docs/hub/api ; https://curl.se/libcurl/c/CURLOPT_RESUME_FROM_LARGE.html ; https://curl.se/libcurl/c/CURLOPT_PROTOCOLS_STR.html ; https://curl.se/libcurl/c/CURLOPT_XFERINFOFUNCTION.html . Host libcurl, CA store and TLS stack are used; runtime audit remains required.


## Hybrid preview and structural checks

Controller executes two independent requests using identical source and target text, sequentially, forcing retention off and unloading between them and on exit. Both must advertise the selected languages. If both succeed, the primary is NMT unless only the LLM preserved the limited named-placeholder multiset and positional printf sequence; the raw alternative remains visible and copyable. Other structural checks are advisory, not a scoring function. One-engine failures are explicitly labeled; cancellation discards all output. Quality checks are toolkit-independent linear scans followed by token multiset sorting, no new dependencies, extra inference or networking. ASCII digit runs, uppercase acronyms, simple named placeholders, a small printf subset and CR/LF line counts are intentionally incomplete and may flag valid localization. Semantic quality estimation, contextual refinement, glossaries, proper named-entity handling and reference-based validation are not implemented. No confidence percentage or automatic post-edit is offered.

## Offline evaluation

A separate development-only benchmark target consumes explicit bounded aligned UTF-8 input/reference files. It uses the same controller and application instance lock, no network, and writes aggregate metrics only to stdout. Corpus chrF2 accumulates clipped Unicode character n-gram counts per segment, without treating score as confidence. Partial successful subsets are labeled noncomparable; paired hybrid scores share identical segment coverage. Request timing includes model loading and hybrid sequential unloads; process maximum RSS excludes separate GPU memory measurement. See benchmarks/README.md. No benchmark binary or reference data in the AppImage.

## Local import and preferences

The GTK 4.10 asynchronous file dialog uses a weak window reference and modal selection. Import is serialized through the existing worker and manager lock; an opened non-symlink regular file must match registered size and digest. A bounded copy hashes bytes while writing an exclusive private temporary file, syncs and publishes without replacement. Cancel/failure removes only that temporary file. An explicit save action persists numeric non-content preferences in a bounded versioned file under Config, using private staging and atomic rename. Corrupt settings are reported and defaults used. GPU offload remains session-local. No polling or background save, no license acceptance persistence. Runtime and actual model import tests pending.

## Request-local NMT reuse and idle resource controls

Line-independent NLLB requests already use deterministic beam decoding (beam=4, sampling_topk=1). Exact trimmed line bodies share the same model/language pair/options within a request, so memoize only those results, capped at 64 entries and 256 KiB decoded bytes; keys refer to immutable request storage. No cross-request cache, history, approximate matching or extra persistent data. Output is limited to 2 MiB and never silently truncated. The GUI's Release models operation uses the existing serial worker to unload both backends, with no timer or polling, leaving current results intact. The headless idle CPU test measures the worker process via getrusage; retained-NMT smoke reports CPU time during a 500 ms quiet interval. This is not a GUI, Vulkan or target-device power measurement. See pinned CTranslate2 v4.6.0 include/ctranslate2/translation.h and https://opennmt.net/CTranslate2/performance.html; GTK thread handoff follows https://docs.gtk.org/gtk4/section-threading.html .

## Unicode advisory verification

The core uses GLib (already needed by GTK and the inference adapters) for validated UTF-8, decimal digit values, Unicode categories and canonical NFC comparison. The original text and generated text remain byte-for-byte unchanged. Numbers compare decimal runs with limited leading signs and immediate percent suffixes, not arbitrary locale-aware numeric values. Acronym matching uses uppercase Unicode letter sequences; Unicode line and paragraph separators count as breaks. The bounded session glossary uses literal, case-sensitive NFC substring counts, not morphological analysis or token boundaries. Both hybrid candidates receive independent warnings, but glossary and numeric checks do not alter the selection rule. No new model, networking, persistent glossary or periodic operation. References: https://docs.gtk.org/glib/func.unichar_digit_value.html ; https://docs.gtk.org/glib/func.utf8_normalize.html ; https://docs.gtk.org/glib/func.utf8_validate.html .

## Explicit dictionaries and progress

Private preferences and dictionary writes share bounded file I/O, owner/mode/link checks, exclusive temporary files, fsync and atomic rename. Dictionary filenames are constructed only from a fixed language-code allowlist and validated distinct pairs; empty text clears saved entries. The session buffer is not automatically saved or loaded, and pair changes clear it. Explicit load replaces session text. GTK progress events are generated by the existing serialized worker and delivered to the main context at most once per increasing integer work-budget percentage; weak references and operation IDs prevent stale updates. The budget is not an ETA, and completion is communicated independently. No polling or background writes.

## Source language identification

Optional CLD2 is a native library with embedded statistical tables, loaded as a normal linked dependency when enabled. The controller invokes it only for an explicit Auto translation request, before model loading, on the serialized worker. Validate input and minimum letter count; accept only a reliable, dominant approved language, reject uncertain cases and Norwegian varieties. Resolve once for both hybrid engines; reject identical target and auto with glossary. CLD2 text coverage is not calibrated confidence. No per-keystroke work, disk model loading, network, debug flags or persistent detection history. Official API: https://github.com/CLD2Owners/cld2/blob/master/public/compact_lang_det.h . Debian package: https://packages.debian.org/trixie/libcld2-0 .

## Oversized NMT lines

The NLLB adapter keeps its original deterministic 510-piece body budget for normal lines. An oversized line is planned at conservative sentence marks with exact tokenizer counts and greedy adjacent sentence grouping; the planner borrows source slices and preserves separators, rejects unbreakable segments and caps candidate boundaries and chunks. Translation is sequential on the same worker with cancellation checks, existing beam search and request-local memoization. No partial result or silent truncation. A warning discloses cross-segment context loss. The heuristic is not a full linguistic sentence boundary detector; LLM segmentation and multilingual evaluation remain pending.

## Experimental model admission

Development-only Marian probe is a separate executable, linked only when NMT and benchmark are enabled, not installed or packaged. Its explicit script verifies exact Git commit and three known SHA-256 values against pinned LFS metadata; small config/vocabulary blobs are read from the pinned Git tree, not mutable main. The probe uses separate source and target tokenizers, a candidate-specific EOS policy and bounded INT8 beam decoding. It reports aggregate test metrics only. No automatic admission to model catalog or runtime model selection; validation of upstream tokenizer/decoder parity and independent reference quality remain gates. See docs/model-candidates.md.

## Resumption and cancellation correctness

Model downloads use the final-request Content-Range header through curl_easy_header (libcurl >=7.83); a resumed response must uniquely identify the exact requested suffix of the pinned asset. Incorrect appended bytes are rolled back to the original offset, and final SHA-256/size remains authoritative. Hash reads are bounded to the initial file length. Workers check cancellation before starting an operation; after the operation has crossed its own commit point, its outcome is preserved. Translation controller and adapters still check cancellation cooperatively; structural hybrid preference cannot regress other detected checks. See https://curl.se/libcurl/c/curl_easy_header.html and https://curl.se/libcurl/c/CURLOPT_RESUME_FROM_LARGE.html .

## Experimental Marian runtime

The existing CT2 NMT adapter owns only one resident translator. An explicit session model enum selects pinned NLLB or pinned Marian English→Indonesian; changing the model or CPU thread count unloads the old translator before loading. Marian uses separate target SentencePiece and no NLLB prefixes, with identical bounded segmentation and deterministic beam decoding. Controller rejects unsupported directional pairs in NMT and hybrid modes. Catalog index 4 is a directory package; existing GGUF indices remain unchanged. Directory asset spans allow the manager to share verified download, inspect and safe known-file removal. No automatic model selection or persistence of the experimental selector. Real CI runtime smoke is opt-in; upstream parity remains pending.

## Redirect-safe payload cap

A small pinned JSON asset may be retrieved through a redirect with an intermediate Content-Length greater than the final asset size. Build #17 failed with libcurl's maximum-file-size error, consistent with that scenario; original diagnostics did not identify the asset. The download callback enforces the cumulative staging bound before any write rather than relying on CURLOPT_MAXFILESIZE_LARGE over redirects. Overflow rejects the whole callback chunk and rolls back to the pre-transfer offset. Final status/range, exact size and SHA-256 verification still gate publication. See https://curl.se/libcurl/c/CURLOPT_WRITEFUNCTION.html and https://curl.se/libcurl/c/CURLOPT_MAXFILESIZE_LARGE.html . Live smoke intentionally interrupts a weight transfer and resumes it; new CI pending.

Controlled local reproduction on libcurl 8.10.1: a 302 redirect with 512-byte Content-Length followed by a 223-byte final body yielded curl exit 63 with the 223-byte maximum-file-size option, and exactly 223 bytes with that option omitted. The actual revised model manager and live HTTPS path still require CI verification.

## Aligned external evaluation

A development-only offline Python standard-library utility reads bounded pinned Git JSONL blobs from an authorized FLORES+ checkout, or verifies materialized local LFS payloads against their immutable pointers. Full commit, language/script/variant, devtest split, unique IDs and row counts are checked; the two languages are joined by ID with no missing-row intersection. Private source/reference output and a provenance manifest are written only on explicit request. No data or Python is bundled. The benchmark uses the same runtime model selector for NLLB and Marian, with cold first-request, all-request and warm-median latency metrics. No full-corpus score until the authorized data and actual runs are available.
