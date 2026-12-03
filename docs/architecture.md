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
