# Development roadmap

Read alongside AGENTS.md. A checked item denotes implemented source or a verified test, not a production-readiness claim.

## Phase 1 — Foundation (in progress)
- [x] Repository structure, complete handoff, roadmap, changelog and build configuration.
- [x] C++23 backend contract, request validation, missing-engine errors and cancellable single-job worker with blocking wait.
- [x] Private application root and cache redirection before GUI initialization.
- [x] Initial native Wayland-only GTK frontend source (not yet compiled or tested on a Wayland desktop).
- [x] Zen 3 release flags and CMake IPO configuration; core locally compiled directly with GCC 14 and LTO.
- [x] Local core tests for storage, symlink rejection, missing backends, cancellation and concurrent-submission rejection.
- [ ] Verify full GUI compilation, Wayland launch, CJK/RTL/IME/clipboard, filesystem writes, and idle wakeups on Debian 13.
- [ ] Connect worker completions and progress to the GUI main context with safe cancellation/shutdown.
- [ ] Add settings, model selectors, status and explicit startup error handling.

## Phase 2 — NMT
- [ ] Pin and build CTranslate2 CPU-only with AMD-compatible oneDNN and quantization support; no Python runtime.
- [ ] Evaluate Marian/OPUS-MT, NLLB-200 and MADLAD-400 for model/license/tokenizer/language compatibility; benchmark before selecting a default.
- [ ] Implement model loading, detection, tokenizer, language mapping, NMT-only inference and multilingual correctness tests.

## Phase 3 — LLM
- [ ] Pin llama.cpp CPU/Vulkan only, no server/examples/training/telemetry.
- [ ] Verify TranslateGemma and Tencent Hy-MT model families, exact GGUF variants, licenses, supported languages and templates.
- [ ] Implement model lifecycle, cancellation, resource controls, LLM-only translation and compatibility registry.

## Phase 4 — Model management
- [ ] Explicit Hugging Face search, restrictive family registry and language/quant/license/size information.
- [ ] Resumable cancellable downloads with available integrity verification, safe paths, local import and deletion.
- [ ] Reject unverified models and remote executable code; no automatic requests.

## Phase 5 — Hybrid
- [ ] Sequential candidates, terminology/format/numbers/names checks, documented uncertainties.
- [ ] Validate model-specific post-edit capability; add selection/quality estimation only with evidence.
- [ ] Evaluate back-translation and semantic similarity without treating them as correctness proof.

## Phase 6 — Evaluation
- [ ] FLORES/WMT or suitable verified datasets; multiple directions including English, Indonesian, Japanese, German and Norwegian.
- [ ] chrF/BLEU and appropriate COMET/human error assessment, regression fixtures for ambiguity, idioms, long text, technical terms, names, numbers and formatting.
- [ ] Compare NMT, LLM and hybrid. No fabricated confidence scores or benchmarks.

## Phase 7 — Performance and privacy
- [ ] Measure CPU/GPU use, bandwidth, memory pressure, model retention, cancellation and true idle on Ryzen 7735HS/Radeon 680M.
- [ ] Profile CPU/Vulkan inference, quantized kernels, allocations, cache, synchronization, compiler PGO and LTO.
- [ ] Audit all dependency logging, telemetry, filesystem writes and network activity. No continuous inference, polling or timers.
- [ ] Validate quality regressions before accepting any numerical optimizations.

## Phase 8 — Distribution
- [ ] Cached GitHub Actions build and GUI compilation verification.
- [ ] Single AppImage with no model weights, bundled runtime dependency/license audit.
- [ ] Test on Debian 13 Wayland, publish release only after verification, document installation and model setup.

Future document/OCR/subtitle/screen translation is out of initial scope.
