# Repository development instructions

Read this file and `ROADMAP.md` before substantial changes. The repository is `GraderGamer2/UndefinedFantasticTranslator`; the application name and storage directory are `UndefinedFantasticTranslation`, as specified below. The original pre-repository statement is historical. Record actual implementations, tests and limitations in `CHANGELOG.md`; do not mark roadmap items complete without evidence. Batch related edits before pushing; release compilation requires explicit readiness.

# Development Handoff — UndefinedFantasticTranslation

## 1. Project overview

Develop a native, lightweight, modular, offline-first Linux desktop translation application called **UndefinedFantasticTranslation**.

The application should combine a dedicated neural machine translation (NMT) engine with translation-specialized large language models (LLMs) to achieve high translation accuracy while maintaining efficient hardware utilization.

This is a dedicated translation application, not a general-purpose AI chatbot.

Development priorities, in order:

1. Translation accuracy.
2. Application correctness and stability.
3. Inference performance.
4. Memory and power efficiency.
5. Minimal dependencies and binary size.
6. Privacy.

No repository or source code has been created yet. This document represents the initial development specification.

## 2. Target hardware and operating system

Develop and optimize specifically for the following environment:

- Computer: Beelink SER6 Pro.
- CPU: AMD Ryzen 7 7735HS.
- CPU architecture: Zen 3+.
- CPU configuration: 8 cores, 16 threads.
- GPU: AMD Radeon 680M integrated graphics.
- GPU architecture: RDNA 2.
- Operating system: Debian 13.
- Desktop environment: GNOME.
- Display protocol: Wayland.
- Display resolution: 1920×1080.
- Architecture: Linux x86-64.
- GPU compute backend: Vulkan.

Do not add support for Windows, macOS, X11, NVIDIA CUDA, Apple Metal, or unrelated platforms unless explicitly requested later.

Distribute the application as a single AppImage.

## 3. Programming language and architecture

Use low-level, compiled programming languages.

Preferred languages:

- C++23 for the application and inference orchestration.
- C where appropriate for low-level components.
- Assembly only when profiling demonstrates a meaningful benefit over compiler-generated code.
- GLSL/SPIR-V for custom Vulkan compute operations, if necessary.

Do not introduce:

- Electron.
- Node.js.
- Python runtime dependencies.
- Browser-based application frontends.
- Unnecessary local HTTP servers.
- Unnecessary interprocess communication.
- Heavy application frameworks without a demonstrated requirement.

Use a native Wayland frontend with an event-driven architecture. Necessary text-rendering, font-shaping, Unicode and Wayland protocol libraries are acceptable.

Ensure correct multilingual text rendering, including CJK characters, right-to-left scripts, Unicode combining characters, clipboard operations and input method support.

Prefer a single executable containing modular backend components wherever practical.

## 4. Modular backend architecture

Design the backend around independently replaceable modules.

Proposed architecture:

```text
Native Wayland frontend
          |
Translation controller
          |
          +-- NMT inference module
          |      └── CTranslate2
          |
          +-- Translation LLM module
          |      └── llama.cpp / Vulkan
          |
          +-- Translation verification module
          |
          +-- Language detection module
          |
          +-- Tokenization module
          |
          +-- Terminology and glossary module
          |
          +-- Hugging Face model manager
          |
          +-- Translation memory module
          |
          └── Local storage manager
```

Each inference engine must implement a common translation interface.

The interface should support:

- Source and target language selection.
- Automatic source language detection.
- Translation requests.
- Contextual information where supported.
- Model loading and unloading.
- Model capability reporting.
- Progress reporting.
- Cancellation.
- Error reporting.
- Resource utilization controls.

Avoid tightly coupling the frontend to specific inference libraries or model architectures.

Replacing or updating one backend should not require rewriting the entire application.

## 5. Dedicated neural machine translation backend

Use CTranslate2 as the initial dedicated machine translation backend.

Target efficient CPU inference using:

- AMD-compatible oneDNN optimizations where appropriate.
- AVX2.
- FMA.
- INT8 quantization.
- Efficient batching.
- Reusable inference buffers.
- Hardware-aware thread scheduling.

Candidate translation model families include:

- MarianMT.
- OPUS-MT.
- NLLB-200.
- MADLAD-400.

NLLB-200 600M INT8 is a potential initial testing model due to its broad language coverage.

However, benchmark available alternatives before permanently selecting the default model.

Verify model licenses, tokenizer compatibility, language coverage and CTranslate2 support against current official documentation.

Do not require Python to perform normal inference. If model conversion requires Python, perform conversion during development or provide compatible preconverted model packages.

## 6. Translation-specialized LLM backend

Use llama.cpp with Vulkan acceleration.

Compile only the required CPU and Vulkan backends.

Remove unnecessary inference backends, example applications, server components, training functionality and dependencies where possible.

**Only translation-specialized LLMs are permitted.**

Potential model families to investigate include:

- TranslateGemma.
- Tencent Hy-MT.
- Other explicitly translation-trained, llama.cpp-compatible models.

Verify current model availability, architecture compatibility, licenses, supported languages and prompt templates before adding them.

Support appropriate GGUF quantization formats, including commonly available Q4, Q5, Q6 and Q8 formats.

Do not introduce arbitrary quantization restrictions unless required for compatibility.

The LLM backend must support independently downloadable and replaceable models.

Do not bundle a large LLM directly inside the AppImage.

## 7. Hugging Face model browser

Implement a native, built-in Hugging Face model browser for discovering and downloading translation models.

The model browser must not behave like an unrestricted general-purpose LLM browser.

### Model eligibility requirements

A model should only be eligible when:

- It is specifically trained or fine-tuned for machine translation.
- Its architecture is compatible with the relevant inference backend.
- Its required tokenizer and auxiliary assets are available.
- Its translation prompt template is known where applicable.
- Its supported language pairs can be determined.
- Its provenance can be reasonably established.

Do not rely exclusively on Hugging Face task tags, because repository metadata may be incomplete or inaccurate.

Maintain a modular translation-model compatibility registry identifying approved model families, formats, prompt templates and capabilities.

General-purpose chat models should not appear in the supported model browser, even if they are capable of translation.

Apply equivalent compatibility checks to manually imported models.

### Model browser functionality

Implement:

- Translation-model search.
- Model family filtering.
- Supported language information.
- Quantization selection.
- Download size information.
- Model license information.
- Model compatibility indicators.
- Download progress.
- Download cancellation.
- Resumable downloads.
- Available integrity verification.
- Installed model management.
- Model deletion.
- Local GGUF import for compatible translation models.

Never execute arbitrary Python scripts, remote model code or untrusted executable content from Hugging Face repositories.

The application should not contact Hugging Face unless the user performs an operation requiring network access.

## 8. Translation modes

Provide three selectable translation modes.

### NMT-only mode

- Uses the dedicated machine translation model.
- Prioritizes speed and low resource consumption.
- Performs lightweight structural and terminology verification.
- Does not require an LLM.

### LLM-only mode

- Uses a translation-specialized GGUF model.
- Supports contextual translation where the model permits it.
- Uses Vulkan acceleration when enabled.
- Performs structural translation verification.
- Does not require an NMT model.

### Hybrid mode

- Uses both the dedicated machine translation model and the translation-specialized LLM.
- Prioritizes translation accuracy.
- Produces independent translation candidates when beneficial.
- Compares candidates.
- Performs supported contextual refinement.
- Verifies terminology and semantic consistency.
- Selects the strongest available translation.
- Highlights unresolved translation uncertainties where practical.

Hybrid mode must not blindly replace the dedicated translation engine's output with the LLM's output.

Some translation-specialized LLMs may be excellent translators but poor editors or evaluators. Enable post-editing and other specialized operations only when supported by the model and demonstrated through testing.

## 9. Translation accuracy pipeline

Develop a robust automatic translation quality-control system.

Proposed pipeline:

```text
Original text
     |
Language identification
     |
Text segmentation and context preparation
     |
Terminology and formatting analysis
     |
     +-- Dedicated NMT translation
     |
     +-- Translation-specialized LLM translation
     |
Candidate comparison
     |
Error detection
     |
Supported contextual refinement
     |
Translation verification
     |
Final candidate selection
     |
Final translation
```

Implement accuracy-enhancing techniques where they provide demonstrated benefits:

- Paragraph-level context.
- Context-aware sentence segmentation.
- Idiom preservation.
- Terminology consistency.
- Proper noun preservation.
- Numerical consistency.
- Date and time preservation.
- Negation preservation.
- Detection of omitted information.
- Detection of invented information.
- Formatting preservation.
- Translation memory.
- User-defined dictionaries.
- Back-translation.
- Independent translation candidate comparison.
- Semantic similarity assessment.
- Quality estimation.

Consider optional lightweight multilingual embedding or translation quality-estimation models when their accuracy benefit justifies their resource requirements.

Do not treat semantic similarity or back-translation alone as proof of translation correctness.

### Strict translation requirements

The translation system should preserve:

- Original meaning.
- Writing tone.
- Formality.
- Names.
- Numerical values.
- Technical terminology.
- Paragraph structure.
- Intentional ambiguity.
- Relevant cultural context.

It should not unnecessarily summarize, embellish, omit, sanitize or paraphrase the source text.

When there are several valid interpretations, optionally indicate the ambiguity instead of confidently inventing a meaning.

## 10. Accuracy benchmarking

Translation quality must be measured rather than assumed.

Research and investigate appropriate multilingual benchmarks, including:

- FLORES-200 or suitable successors.
- WMT translation datasets.
- Human-translated reference datasets.
- COMET or compatible evaluation approaches.
- chrF.
- BLEU.
- Human error assessment where feasible.

Include tests covering:

- English.
- Indonesian.
- Japanese.
- German.
- Norwegian.
- Additional supported languages.

Test multiple translation directions rather than only translations into English.

Evaluate:

- Everyday conversations.
- Technical documentation.
- Academic writing.
- Idioms.
- Informal expressions.
- Formal writing.
- Long documents.
- Ambiguous sentences.
- Mixed-language text.
- Numbers, dates and named entities.

Compare NMT-only, LLM-only and hybrid translation modes.

Do not assume hybrid translation automatically produces better results. Retain each additional verification or refinement stage only when testing demonstrates that it improves reliability.

Avoid presenting uncalibrated model scores as accurate confidence percentages.

## 11. Hardware-specific compiler optimization

Optimize release builds specifically for the AMD Ryzen 7 7735HS.

Use an appropriate modern GCC or Clang toolchain.

Initial GCC-oriented optimization candidates:

```bash
-O3
-march=znver3
-mtune=znver3
-flto=auto
-fno-fat-lto-objects
-ffunction-sections
-fdata-sections
-fvisibility=hidden
-DNDEBUG
```

Linker optimization candidates:

```bash
-flto=auto
-Wl,--gc-sections
-Wl,-O2
-Wl,--as-needed
```

Adapt flags to the selected compiler, linker and dependency requirements.

Use full link-time optimization across compatible components.

Investigate:

- Profile-guided optimization.
- Interprocedural optimization.
- Dead-code elimination.
- Function inlining.
- Symbol stripping.
- Static linking of suitable dependencies.
- Linker optimization.
- AMD-specific SIMD kernels.
- Quantized inference kernels.
- Cache-friendly data structures.
- Memory alignment.
- Memory allocation reduction.
- Reusable tensor buffers.
- Efficient tokenization.
- Reduced unnecessary memory copying.
- Efficient Vulkan shader execution.
- Vulkan pipeline caching.
- GPU buffer reuse.
- CPU/GPU synchronization reduction.

Do not use `-march=native` on GitHub-hosted compilation runners because the runner's processor may differ from the target hardware.

Explicitly target Zen 3.

Do not indiscriminately enable unsafe floating-point optimizations such as `-ffast-math`.

Any potentially lossy numerical optimization must pass translation accuracy regression tests.

Do not sacrifice stability, correctness or model compatibility for theoretical performance gains.

## 12. CPU and GPU resource management

The Radeon 680M shares system memory and memory bandwidth with the CPU.

Consequently, running both inference engines at maximum utilization simultaneously may reduce performance.

Initially implement sequential inference execution for hybrid mode.

Benchmark alternative scheduling strategies before adopting concurrent execution.

Support:

- Configurable CPU thread count.
- Hardware-aware default thread settings.
- Configurable Vulkan GPU offloading where supported.
- Automatic memory management.
- Model memory mapping where supported.
- On-demand model loading.
- Optional model unloading.
- Translation cancellation.
- Memory pressure awareness.

Avoid oversubscribing GPU memory or causing desktop instability.

## 13. True idle behavior

When the application is not translating, downloading or performing an explicitly requested operation, it must remain genuinely idle.

Implement:

- Blocking Wayland event handling.
- Sleeping worker threads.
- Condition-variable-based task scheduling.
- Event-driven rendering.
- Rendering only when necessary.
- No continuous GPU compute dispatch.
- No unnecessary polling.
- No idle inference.
- No animated interface elements.
- No unnecessary periodic timers.
- No background update checks.

Provide configurable model retention behavior.

Keeping a model loaded in memory must not cause continuous inference or background GPU utilization.

Measure idle CPU usage, GPU activity and unnecessary wakeups during development.

## 14. Strict filesystem policy

The application may create only one application-owned persistent root directory inside the user's home directory:

```text
~/.UndefinedFantasticTranslation/
```

Proposed internal structure:

```text
~/.UndefinedFantasticTranslation/
├── Models/
│   ├── NMT/
│   └── LLM/
├── Cache/
├── Dictionaries/
├── Tokenizer/
├── Shaders/
├── settings.json
└── memory.db
```

All application-owned configuration, models, caches, dictionaries, temporary downloads and optional translation memory must reside within this directory.

Do not create application-owned persistent files or directories under:

```text
~/.config/
~/.cache/
~/.local/
~/.huggingface/
```

Redirect third-party library caches and Hugging Face-related storage wherever configurable.

Audit dependency behavior to detect unexpected filesystem writes.

System-managed resources outside the application's control should be distinguished from application-created files.

Explicitly requested exports may be saved to a user-selected location.

Translation history and persistent translation memory should be disabled by default.

## 15. Complete logging and telemetry removal

The production application must not generate persistent logs.

Disable or remove:

- Application logging.
- llama.cpp inference logging.
- CTranslate2 inference logging.
- Vulkan debugging and validation output in production.
- Hugging Face telemetry.
- Usage analytics.
- Application-generated crash reports.
- Persistent profiling output.
- Background diagnostic reporting.
- Automatic update checks.
- Unnecessary network requests.

Inspect third-party libraries for independent logging and telemetry behavior.

Do not merely hide log messages in the interface while continuing to write them to files.

Use direct, nonpersistent interface error messages for necessary error reporting.

Debugging and benchmarking instrumentation may exist in development-only builds, but must not be included or enabled in production releases.

GitHub Actions build output is separate from runtime application logging and may remain available for compilation troubleshooting.

## 16. Initial graphical interface

Create a lightweight, functional translation interface.

Initial features:

- Source text panel.
- Translated text panel.
- Source language selection.
- Target language selection.
- Automatic language detection.
- Language swapping.
- Translate button.
- Translation cancellation.
- Copy translation.
- Clear input.
- Translation mode selection.
- NMT model selection.
- Translation LLM selection.
- Hugging Face model browser.
- Installed model management.
- Settings.
- Optional glossary management.
- Translation uncertainty indicators.

Translation should be explicitly initiated by the user by default to avoid triggering inference continuously while typing.

Prioritize usability, multilingual text correctness and low resource consumption over decorative visual effects.

Do not add animations.

## 17. Offline operation and privacy

After compatible models and required tokenizer assets have been downloaded, translation must function entirely offline.

Do not send source texts, translated texts, documents or inference prompts to remote services.

Network access should be restricted to explicitly requested operations such as searching Hugging Face and downloading models.

Do not integrate:

- Google Translate APIs.
- DeepL APIs.
- OpenAI APIs.
- Other paid translation APIs.
- Remote inference providers.

The translation pipeline must operate locally.

## 18. Future expansion

Design the modular architecture so that the following features can be added later without substantial backend redesign:

- Document translation.
- PDF translation.
- DOCX translation.
- Subtitle translation.
- OCR.
- Image translation.
- Screen-region translation.
- Clipboard translation.
- Bilingual document viewing.
- Batch translation.
- Advanced terminology dictionaries.

These are future possibilities, not mandatory initial implementation requirements.

Prioritize the core text translation system first.

## 19. GitHub repository and compilation workflow

When a GitHub repository is established, include:

```text
AGENTS.md
ROADMAP.md
README.md
LICENSE
CMakeLists.txt
```

Maintain `AGENTS.md` and `ROADMAP.md` as authoritative development instructions.

Ensure future development sessions read these files before modifying the project.

Use CMake or another suitable low-overhead native build system.

Implement GitHub Actions compilation using standard Linux hosted runners.

Implement dependency and compilation caching to avoid unnecessarily rebuilding unchanged components.

Package successful release builds as a single AppImage.

Do not include downloaded model weights inside the AppImage.

Avoid repeatedly triggering GitHub Actions workflows while making related changes.

Prepare, review and validate the complete set of changes before triggering a release compilation workflow.

If compilation fails, inspect the actual failure, fix its root cause and avoid speculative changes.

## 20. Development roadmap

### Phase 1 — Foundation

- Establish repository structure.
- Create development documentation.
- Implement native Wayland frontend.
- Implement modular translation interfaces.
- Implement strict filesystem management.
- Establish optimized compilation configuration.

### Phase 2 — Dedicated translation engine

- Integrate CTranslate2.
- Implement compatible translation model loading.
- Implement language detection and tokenization.
- Implement NMT-only translation.
- Test multilingual correctness.

### Phase 3 — Translation LLM engine

- Integrate llama.cpp.
- Enable Vulkan acceleration.
- Implement GGUF model loading.
- Implement translation-specific prompt handling.
- Implement LLM-only translation.
- Implement translation model compatibility checks.

### Phase 4 — Model management

- Implement Hugging Face integration.
- Restrict discovery to translation-specialized models.
- Implement download and integrity verification.
- Implement installed model management.
- Implement local model imports.

### Phase 5 — Hybrid translation

- Implement candidate generation.
- Implement terminology verification.
- Implement structural consistency checks.
- Implement supported contextual refinement.
- Implement candidate comparison and selection.
- Investigate quality estimation and back-translation.

### Phase 6 — Testing and accuracy evaluation

- Benchmark supported translation engines.
- Test individual language pairs.
- Compare translation modes.
- Identify regressions.
- Validate long-text handling.
- Fix discovered bugs.

### Phase 7 — Performance optimization

- Audit the entire codebase.
- Profile CPU and GPU inference.
- Optimize memory utilization.
- Optimize quantized inference.
- Implement validated compiler optimizations.
- Verify true idle behavior.
- Remove unnecessary dependencies.
- Audit runtime logging and filesystem writes.

### Phase 8 — Distribution

- Complete AppImage packaging.
- Establish cached GitHub Actions builds.
- Test on Debian 13 GNOME Wayland.
- Publish initial release builds.
- Document installation and model setup.

## 21. Instructions for the developing AI agent

Before implementing any substantial feature:

1. Read the complete development specification.
2. Inspect the current repository and existing implementation, if available.
3. Consult current official documentation for relevant libraries.
4. Research upstream implementation details where necessary.
5. Verify model compatibility rather than making assumptions.
6. Evaluate potential performance and accuracy tradeoffs.
7. Implement changes carefully.
8. Run relevant tests.
9. Update the roadmap and development documentation.
10. Report completed work and remaining limitations accurately.

Do not fabricate benchmarks, testing results or hardware performance measurements.

Do not claim that functionality has been implemented unless it is actually present in the code.

Do not introduce unnecessary features that conflict with the application's dedicated translation purpose.

When optimizing, prioritize measured improvements rather than adding compiler flags indiscriminately.

When fixing bugs, investigate the underlying cause rather than merely suppressing the symptom.

When reviewing the repository, inspect the entire relevant codebase rather than exclusively focusing on the most recently modified component.

Quality takes precedence over development speed.

## 22. Final project objective

UndefinedFantasticTranslation should become a fast, lightweight, private and accurate offline translation application designed specifically for the AMD Ryzen 7 7735HS and Radeon 680M running Debian 13 GNOME Wayland.

Its distinguishing feature should be a modular hybrid translation system that combines specialized neural translation engines, translation-trained LLMs and empirically validated translation verification techniques.

The application must remain a dedicated translator, with minimal overhead, no telemetry, no persistent runtime logging, no unnecessary background activity and complete user control over locally installed translation models.
