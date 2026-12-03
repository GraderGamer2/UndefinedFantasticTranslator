# UndefinedFantasticTranslation

An early-stage, native, offline-first translation application for Debian 13 GNOME Wayland on the AMD Ryzen 7 7735HS / Radeon 680M. The repository name is UndefinedFantasticTranslator; the application and storage root use UndefinedFantasticTranslation.

**Current milestone: integrated dual-engine development preview, entering acceptance testing.** [Build #35](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47063061862) passed all 24 native regressions, real NLLB inference, actual packaged headless Wayland UI/worker tests, a limited model-free IPv4/IPv6 destination trace and disposable HOME final-state checks. [Preview AppImage artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47063061862/artifacts/15698671795) (21,822,805 compressed bytes); [matching target diagnostics](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47063061862/artifacts/15698056561) (14,369,039 compressed bytes). Artifacts expire; consult the latest successful Actions run. Native NLLB and English→Indonesian Marian inference, offline language detection and live Marian download/resume/import/removal have passed CI; the HY-MT and hybrid real-model tests, target GNOME/Vulkan acceptance, representative multilingual evaluation and application license choice remain open. No models are bundled or downloaded automatically. This is not a production release. Sections below include historical milestone records; the roadmap and changelog record current evidence.

## Preview build and model setup

The Actions workflow builds an x86-64 AppImage targeting Zen 3 and Debian 13 GNOME/Wayland, using Ubuntu 24.04 as the compiler baseline. The artifact is a development preview, not a published release. Download the artifact from the successful workflow, extract the ZIP, verify the accompanying SHA-256 file, then make the AppImage executable. The preview intentionally uses the host GTK4/Wayland and system graphics stack; portability beyond the target Debian desktop is not claimed.

Install the [experimental noncommercial NLLB model](https://huggingface.co/osa911/nllb-200-distilled-600M-ct2-int8) explicitly (about 630 MB). The package inherits Meta's CC BY-NC 4.0 license. Read the [original model card](https://huggingface.co/facebook/nllb-200-distilled-600M) and its limitations before accepting:

```sh
bash scripts/fetch-test-model.sh --accept-noncommercial-license
```

This optional setup script downloads only four data files from a pinned revision and checks their SHA-256 hashes before installation. No Python or executable model code is involved. The app verifies the same files when loading the model, and never performs a network request. Select explicit languages or supported automatic source detection; model loading is lazy. Lines exceeding the 510-token body budget are split at conservative sentence boundaries if possible; otherwise they fail without truncation. Beam search cancellation takes effect after the current segment/model operation. The initial NMT model is retained until exit by default. Choose CPU threads (1–16, default 8) and optionally uncheck Keep model loaded to release the model after the next translation. Preferences can now be saved explicitly; GPU layers reset to CPU at startup. No claim of benchmarked quality is made.

## Experimental LLM model (optional)

The adapter targets Tencent's [HY-MT1.5-1.8B](https://huggingface.co/tencent/HY-MT1.5-1.8B-GGUF), pinned at revision `0d49e6cb9e01f6c0896186fc3c6f261cac94f9dd`. Read and comply with the [Tencent HY Community License](https://huggingface.co/tencent/HY-MT1.5-1.8B/blob/main/License.txt) and acceptable-use restrictions before acquiring or using it. The license does not authorize use in the EU, UK or South Korea; no automatic acquisition, license acceptance or model distribution is performed. No affiliation or endorsement by Tencent is implied. The model is a development candidate, not an approved production default. CI does not download these weights or run this model because runner jurisdiction and licensing have not been verified.

If eligible and accepting the license, manually download one of the official files at the pinned revision to `~/.UndefinedFantasticTranslation/Models/LLM/`, then select its quant in LLM-only mode. Q4_K_M (~1.13 GB), Q6_K (~1.47 GB) and Q8_0 (~1.91 GB) are registered with their published SHA-256 hashes. The app refuses any other file contents. Q5 variants are not published by the selected official repository; other validated models/quants may be registered later. Explicit languages only; Norwegian remains NMT-only. GPU layers default to 0 (CPU); manually increase from 1 to 16 only after confirming Vulkan0 is the target Radeon 680M. This conservative experimental limit and memory check do not guarantee desktop stability. Context is bounded, no silent truncation or partial result, no external context or hybrid evaluation yet.

To compile the optional backend yourself, install `libvulkan-dev glslc`, checkout llama.cpp commit `c0d04303400e64a798506e3f2342940ae268db15`, and add `-DUFT_LLM=ON -DUFT_LLAMA_SOURCE_DIR=/path/to/llama.cpp` to the existing configuration. The AppImage uses host Vulkan loader/driver; no CUDA, servers, model weights or unrelated GPU backends are bundled.

## Build (Debian 13)

```sh
sudo apt install build-essential cmake ninja-build pkg-config libgtk-4-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/UndefinedFantasticTranslation
```

Wayland is required for the GUI. The release build explicitly targets Zen 3 with IPO/LTO and section garbage collection; use `-DUFT_ZEN3=OFF` for testing on another x86-64 CPU. To test without GTK, configure with `-DUFT_BUILD_GUI=OFF`. No Python or local web server is required at runtime. The command above builds the foundation without the optional NMT engine. To build the engine, install the pinned CTranslate2 CPU SDK using the workflow recipe, install libsentencepiece-dev, libprotobuf-dev and nlohmann-json3-dev, and configure with `-DUFT_NMT=ON -DCMAKE_PREFIX_PATH=/path/to/ct2-prefix`.

The application initializes only `~/.UndefinedFantasticTranslation/` for its own persistent state, with owner-private directories, redirects configurable caches before toolkit initialization, and has no history, network or persistent logging implementation. The filesystem and idle behavior of third-party libraries still require on-device auditing.

## Development

- [AGENTS.md](AGENTS.md): full authoritative handoff and constraints.
- [ROADMAP.md](ROADMAP.md): implementation status and acceptance gates.
- [CHANGELOG.md](CHANGELOG.md): changes and evidence, including known limitations.
- [docs/architecture.md](docs/architecture.md): initial architecture and dependencies.

License selection is pending the repository owner's decision; see [LICENSE](LICENSE).


## Native model manager (preview)

Expand **Hugging Face model manager**. Search explicitly sends only the search term to Hugging Face's public model API; matches are restricted to the built-in registered repositories (bounded to five pages). The offline selector lists registered NLLB, OPUS-MT and HY-MT variants with approximate sizes and license links. Review and affirm the selected model's terms before clicking Download / resume; no automatic acceptance. Model downloads use pinned HTTPS URLs, bounded transfers, private staging, resumable partials and SHA-256 verification before atomic installation. Both NLLB and GGUF assets have exact published byte-size and SHA-256 checks; progress is measured in transferred bytes, followed by integrity verification. The application prevents concurrent instances using an owner-private advisory lock. Cancel preserves partial files; a server rejecting the resume resets the partial and requires another click. Verify installed checks hashes without networking. Remove requires confirmation, unloads resident engines and removes only known files, including partials. Manual import still works via the documented model paths; native GGUF file-picker import is available in source. No startup network activity or model weights in AppImage.

Build with `-DUFT_MODELS=ON` and `libcurl4-openssl-dev` plus existing GLib and nlohmann-json development dependencies. The target uses the host libcurl/TLS and CA trust store (Debian 13: install libcurl4t64 and ca-certificates if missing). No remote code execution, authentication tokens, Python or web server. Search coverage and live transfer/resume behavior require testing; the included offline regression deliberately does not contact Hugging Face.


## Hybrid translation preview

Select Hybrid to run NMT and LLM independently on the same original text. Both models must support the selected explicit languages; Norwegian is NMT-only. The engines run sequentially and unload their weights even if Keep model loaded is checked, limiting concurrent memory pressure. The two original outputs are visible separately and independently copyable. NMT is the baseline unless the LLM alone preserves all detected literal template placeholders. If one engine fails, the surviving candidate is displayed with an explicit incomplete-hybrid warning; cancellation discards all output. Neither agreement nor preserved tokens prove meaning is correct.

All translation modes flag differences in ASCII digit sequences, uppercase ASCII acronyms, simple named placeholders and a small printf subset (preserving argument order), and line-break counts. Locale formatting, case changes, valid paraphrases and translated names can cause warnings. These checks are intentionally limited, not a complete parser, dictionary, named-entity recognizer, confidence score or quality estimator. Semantic ranking, contextual refinement, glossary and human/reference benchmarking remain pending. No candidate is post-edited or combined silently.

## Development accuracy evaluation

The optional offline `uft_benchmark` target compares aligned reference files against NMT, LLM or hybrid using native corpus chrF2, reports coverage and structural flags, and measures request latency and process peak RSS. See [evaluation protocol](benchmarks/README.md). No dataset or benchmark tool is bundled in the AppImage; no automatic downloads or persistent benchmark reports. Smoke fixtures are illustrative only, not evidence of quality.

[Build #7 hybrid preview artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47021837448/artifacts/15679756551) (20,531,834 compressed bytes, excluding weights) passed CI; real dual-model inference remains unverified.

## Local import and preferences (preview)

Select a registered HY-MT quantization, affirm the model terms, and click **Import local GGUF**. The native GTK file dialog accepts local regular files; the worker streams a copy into private staging, checks the exact size and SHA-256, then atomically installs without overwriting. The original file remains unchanged. Cancellation discards the temporary import; existing download partials are unaffected. No remote import or arbitrary model support.

**Save preferences** writes only language selectors, translation mode, CPU thread count, quantization and retention to `Config/preferences-v1` inside the private application root. No source text, translations, search terms, or license confirmations are saved. GPU offload resets to CPU every startup pending stability tests. Invalid settings fall back to defaults; saving is explicit, with no timers or recurring writes.

The model selector shows the adapter's supported language coverage and whether the currently selected pair is compatible. This is local metadata, not a live remote availability claim. An abnormal process termination can leave an uninstalled private `.uft-import.*` temporary file; do not delete one while the app is active.

## Idle and memory controls

**Release models** unloads both resident engines on the worker immediately when no other operation is active, without deleting files or clearing displayed text. The next translation loads its model again. NMT reuses exact repeated line bodies only within a single request (maximum 64 entries and 256 KiB decoded text, no saved translation memory); preserves line whitespace and uses the same beam size and deterministic sampling settings. NMT output is bounded to 2 MiB per request; oversized results fail rather than truncate. Development tests measure idle process CPU time, including an optional retained-NMT diagnostic. These do not measure GPU power or actual GNOME idle behavior.

## Multilingual structural checks and session glossary

Numeric comparisons normalize Unicode decimal digits (including Arabic-Indic, Eastern Arabic-Indic and fullwidth digits), preserve adjacent percent signs and recognize leading signs in a limited context. Acronym comparison uses Unicode uppercase letter sequences and NFC; Unicode line/paragraph separators count as line breaks. These are advisory heuristics, not a locale-aware numeric/date parser, named-entity system or semantic verifier. Thousands separators, spelled numbers and inflection can still create false positives or false negatives. Original output is never normalized or rewritten.

Expand **Session glossary** and enter one `source phrase => expected target phrase` per line. Exact case-sensitive, NFC-normalized substring occurrence checks report missing expected phrases separately for each candidate. Up to 64 entries, 512 UTF-8 bytes per phrase, 8 KiB overall. Glossary terms are only used for advisory checks, never ranking or prompt injection; persistence is explicit via Save / replace dictionary. Clear, Swap and manual language changes clear the session glossary. Load saved dictionary explicitly to restore terms for the selected pair. GLib is now an explicit core build dependency, already present in the target GTK environment.

[Build #10](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47026145306) passed repeated-line, idle-worker and real NLLB tests. [Download artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47026145306/artifacts/15682500293) (20,519,878 compressed bytes). CI idle diagnostics measured 65 µs CPU over 500146 µs wall (worker only), 6097 µs CPU over 500123 µs wall (retained NLLB); not target desktop or power measurements.

## Saved dictionaries and translation progress

The glossary remains session-only by default. Explicit **Save / replace dictionary** saves validated entries to `Dictionaries/<source>_to_<target>.txt` in private storage; **Load saved dictionary** restores that pair and replaces the current session entries. Saving empty text clears saved entries. Pair changes clear the session buffer, not saved files. No automatic save/load, translation history, or network access. Translation progress is event-driven: NMT reports processed source position, LLM reports its generation-token budget, hybrid divides the work budget between engines. The displayed percentage is not a time estimate and may jump at completion; no polling timer is used.

[Build #11 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47026806319/artifacts/15681724273) (20,582,429 compressed bytes) passed integrated Unicode and glossary regression tests.

## Offline automatic source-language detection

Select **Auto detect (experimental)** and Translate. The optional CLD2 library runs on demand on the existing worker; there is no automatic per-keystroke detection, model download or network request. It accepts a supported dominant language only if the text contains at least 20 Unicode letters, CLD2 reports reliability and at least 90% estimated coverage, with no substantial second language. These thresholds are not calibrated confidence. Short, mixed, unsupported and ambiguous inputs can be rejected. Norwegian Bokmal/Nynorsk must be selected explicitly; CLD2's traditional-Chinese label is rejected rather than mapped to Simplified Chinese; the classifier can still misidentify scripts. Automatic detection currently supports en, id, ja, de, zh-Hans, ko, ar, fr, es. Select a source explicitly when using a glossary. The resolved source is shown in warnings and used by both hybrid candidates. Detection accuracy requires real multilingual benchmark validation. Build with `-DUFT_DETECTION=ON` and `libcld2-dev`; CI bundles libcld2 with its distro license notice. The AppImage does not include translation model weights.

[Build #12](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47029129098) passed, including dictionary and progress compilation; [artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47029129098/artifacts/15683087793) is 20,609,510 compressed bytes. The next CI smoke includes actual NLLB translation via the new auto-source controller path.

## Long NMT text and additional model candidates

NLLB keeps lines that fit its 510-piece body budget unchanged. Over-budget lines are planned into groups at conservative sentence punctuation boundaries; each candidate is checked with the actual SentencePiece tokenizer. Original line breaks and inter-segment ASCII spaces/tabs are preserved. A space is inserted between adjacent CJK sentence segments when the target is not Japanese or Simplified Chinese. No arbitrary token slicing; an unbreakable over-budget sentence fails without a partial result. A warning notes possible context loss. This is not a complete language-specific sentence parser; LLM long-context segmentation remains pending. See [additional model review](docs/model-candidates.md) for OPUS-MT, MADLAD and TranslateGemma admission requirements.

[Build #13 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47031034165/artifacts/15681994853) (21,862,791 compressed bytes) passed auto-source detection and real NLLB translation smoke.

## Development-only Marian candidate

The optional benchmark build now compiles `uft_marian_probe`, not included in the AppImage. To evaluate the pinned English-to-Indonesian OPUS-MT conversion, review the candidate and original model terms, then run `bash scripts/probe-marian.sh --accept-candidate-terms build/uft_marian_probe`. This verifies pinned Git metadata, model/tokenizer hashes and exact lengths, runs a native two-thread INT8/beam-4 smoke against the same illustrative five references, and discards the temporary package. The candidate is not an approved selectable model. See [model admission review](docs/model-candidates.md). [Build #14 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47032109372/artifacts/15684715293) (21,904,527 compressed bytes) passed segmentation and inference regressions.

## Download and cancellation safeguards

Resumed model transfers check the final HTTP Content-Range against the exact registered suffix, roll back unexpected appended bytes, and still require full SHA-256 and size verification before publication. Late cancellation does not hide a committed model operation. Hybrid promotion for preserved placeholders now requires no regression in the existing number, acronym or line-break checks. These are structural heuristics, not semantic rankings. Live transfer verification remains pending.

[Build #15](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47033784862) passed, including the native Marian candidate smoke. [Exact candidate manifest and measured results](docs/model-candidates.md) are recorded; the candidate remains development-only. [Preview artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47033784862/artifacts/15684642109) (21,904,514 compressed bytes).

## Experimental OPUS-MT runtime

Select OPUS-MT English to Indonesian INT8 in the model manager, review the original and conversion terms, accept and download the 76,852,381-byte pinned package. Select the separate NMT model dropdown to use it in NMT or hybrid mode. It supports only English→Indonesian; other pairs are rejected before inference. NLLB remains default at each startup. The adapter shares the same serialized INT8 CPU translator, line handling, bounded segmentation and cache policy; it uses separate source/target SentencePiece tokenizers and no NLLB language tags. Exact SHA-256 checks precede model loading. No GGUF import for directory models. Upstream normalization/tokenizer parity and representative quality remain unverified; the experimental model is never automatically chosen. The optional CI runtime smoke exercises actual model manager download, verification, inference and removal.

[Build #16 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47034328070/artifacts/15686076565) passed all 13 regression tests and real NLLB smoke. Live resumed-transfer validation remains pending.

## Redirect-safe model download (verification pending)

Build #17 compiled and passed all 13 offline regressions and real NLLB inference, but the new native Marian download smoke failed with libcurl's maximum-file-size error before inference. The likely cause is a redirect response larger than the tiny registered JSON asset. The downloader now bounds cumulative written payload bytes in its callback rather than applying the final asset size to the entire redirected HTTP transfer. Oversized payload writes are refused and newly appended bytes rolled back. Exact HTTP status, resumed Content-Range, byte length and SHA-256 remain mandatory. Errors identify the asset and HTTP status without including URLs. The next opt-in Marian smoke requires a deliberately interrupted transfer, retained partial weight bytes, successful resume, verified inference and removal. Live verification pending; no new artifact from build #17.

[Build #18 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47035821838/artifacts/15686186436) (21,858,629 compressed bytes) passed all 13 offline tests and real Marian interrupted-download/resume/inference/removal, retaining 2,986,198 partial bytes. See [benchmark protocol](benchmarks/README.md) for the development-only offline pinned FLORES+ exporter and identical runtime evaluation of NLLB and OPUS-MT. No gated data or Python runtime is distributed with the app.

## Bounded long-text LLM translation

HY-MT accepts up to 128 KiB of valid UTF-8 (the controller limit). The actual tokenizer counts the full model-specific prompt including control markers; requests fitting the existing 2,560-token prompt budget keep the original whole-document prompt, decoding and 1,536-token generation budget. Oversized documents are planned before decoding into bounded line/sentence groups, preserving source CR/LF and surrounding ASCII whitespace outside translated spans. At most 256 translated segments; no arbitrary token slicing, silent truncation or partial result. Each segment has fresh context and sampler, retaining only one loaded weight set. Cross-segment context loss is disclosed; actual HY-MT segmented inference and quality remain unverified. A single over-budget or nonterminating segment fails the whole request. Total output capped at 2 MiB.

[Build #19 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47037815900/artifacts/15686314285) (21,858,630 compressed bytes) passed native benchmark compilation, synthetic exporter tests and NLLB smoke.

## TranslateGemma candidate admission

The optional benchmark build compiles a development-only `uft_gemma_probe`. It checks the exact 2.49 GB community Q4_K_M candidate's SHA-256 and architecture, requires official local processor token-ID fixtures, compares safe control/plain token spans, and offers a separate CPU-only greedy inference smoke after parity passes. No model downloads, new runtime dependencies, or selectable TranslateGemma entry. The gated official processor and pinned raw candidate pointer still need independent verification; see [candidate admission instructions](docs/model-candidates.md). [Build #20 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47039353549/artifacts/15687058183) (21,835,638 compressed bytes) passed integrated HY-MT segmentation compilation and regression tests; actual licensed HY-MT inference remains pending.

## Locale-sensitive numeric verification

For known explicit source/target languages (including resolved Auto), structural checks compare decimal values using a deliberately limited language-default punctuation profile: en/ja/ko/zh-Hans use dot decimal/comma grouping, id/de/es comma decimal/dot grouping, fr/nb/nn comma decimal/nonbreaking-space grouping, and ar accepts Arabic decimal/group marks or the Latin profile. Unicode digits, signs, fullwidth punctuation and percent marks are normalized for comparison only. Strict three-digit grouping is required; leading and fractional zeros remain significant. Dates, times, ranges and malformed number syntax are compared as opaque punctuation-bearing strings; no date conversion or arithmetic. Plain spaces between digits are not merged. Locale variants, scientific notation, spelled numbers, identifiers, reordered numeric associations and mixed-language punctuation remain limitations; no claim of semantic correctness. Hybrid selection will not favor a placeholder fix that introduces a detected numeric regression. Benchmark structural checks use the same language-aware policy; older structural-flag counts are not directly comparable.

[Build #21 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47040320223/artifacts/15686969429) (21,835,640 compressed bytes) passed all 14 native regressions, candidate probe compilation and NLLB smoke. TranslateGemma actual model parity and inference remain pending.

## Model verification and runtime allocation safeguards

Both native inference engines now hash only the registered exact byte length through a shared bounded Linux descriptor reader, with non-following open, regular-file checks, cancellation, EOF probe and before/after identity and timestamp checks. This does not sandbox same-user modifications after verification. NMT enforces the 2 MiB output limit before appending, moves its prepared token vector into the CT2 input batch instead of initializer-list copying, and avoids repeat tokenization on cached segmented spans. No decoding settings changed. See [initial privacy/dependency audit](docs/privacy-audit.md); dynamic Debian 13 verification remains pending. Host GTK links some X11 libraries even though the app uses Wayland only.

[Build #22 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47041874174/artifacts/15688837011) (21,860,999 compressed bytes) passed all 15 native regression tests and actual NLLB smoke.

## Local model folder import

Choose a registered NMT model, accept its terms, then use Import local model to select the exact NLLB or OPUS-MT package folder. For HY-MT the same action selects a GGUF file. Imports are local only, never execute remote code, never modify the source, and refuse extra/missing files, symbolic links and incorrect lengths or hashes. The NMT importer copies verified bytes to a private temporary sibling directory and atomically publishes without replacement. Cancellation removes its own staging files; an unclean process exit can leave temporary folders. Existing partial downloads are not deleted. A directory-sync failure after publication reports installed with uncertain crash durability. Native folder chooser uses GTK 4.10+ FileDialog; desktop portal behavior still needs on-device verification.

[Build #23 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47043673218/artifacts/15689733614) (21,873,225 compressed bytes) passed all 16 regressions and real NLLB smoke. The five-row NLLB chrF2 was 83.613 versus 86.501 in build #22; the cause of this observed variation is unverified and must be controlled before claiming quality parity.

## Startup self-check and NMT reproducibility

Run the AppImage with `--check-startup` from a terminal to explicitly check HOME, private storage initialization and exclusive instance locking without loading GTK, models or network. Exit codes 2–6 distinguish missing HOME, storage failure, unsafe lock, active instance and unavailable lock. Normal launches remain silent at these early failure points; no persistent logs. The diagnostic does create the usual private directories and lock file. It does not test the display, graphics driver or inference. A shared RAII instance lock also protects the benchmark.

[Build #24 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47046341922/artifacts/15689854035) (21,836,301 compressed bytes) passed all 16 native tests and live Marian resume/local import. NLLB five-row chrF2 returned to 86.501; a new opt-in reproducibility script compares output fingerprints under fresh processes, thread counts and explicit AVX2 diagnostic caps. No decoding changes or conclusions about the cause until results are available. See [benchmark protocol](benchmarks/README.md).

## Offline model catalog filtering

The model manager can filter the registered catalog by name/repository/quantization (case-insensitive ASCII terms), NMT/LLM family and the currently selected translation languages, without contacting Hugging Face or loading model weights. Auto source means potential compatibility only; detection still has to resolve a supported pair. Filtering is separate from the explicit online Search Hugging Face action. A hidden selection is cleared instead of switching silently to another model; license/removal confirmations reset when visible models change. Download, verify, remove and import use stable catalog indices, not filtered dropdown positions. No new model admitted or inference settings changed. Online repository search is bounded as described below; live multi-page and actual Wayland UI verification remain pending.

[Build #25 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47047230638/artifacts/15691301504) (21,841,246 compressed bytes) passed 17 native tests and startup/inference diagnostics. Controlled NLLB testing reproduced 86.501 (automatic ISA) and 83.613 (AVX2 caps) on the same Intel Xeon 6975P-C runner; see benchmarks/README.md. No inference settings changed, and Ryzen target quality remains unmeasured.

## Bounded online discovery

Explicit Search Hugging Face follows only the exact HTTPS model-list endpoint through a restricted Link-header grammar, up to five pages of 100 rows, 2 MiB per page and a shared 30-second transfer budget. It stops early if all three registered repositories are found. Unsupported links, loops, later-page failures and caps report incomplete results, never imply a complete absence of matches. No unregistered model becomes selectable; no automatic search, redirect, credentials or download. The live online smoke checks only a known repository; multi-page live behavior remains unverified.

[Build #26 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47049204030/artifacts/15691229038) (21,858,118 compressed bytes) passed 18 native regression tests and actual NLLB smoke (chrF2 86.501). The new twelve-row English/Indonesian illustrative regression corpus covers ambiguity, negation, numeric formatting, dates, placeholders, idioms and technical language; not a representative evaluation.

## Long-document and multilingual diagnostics

The NMT adapter now checks cancellation before loading/reusing the model and immediately after each progress callback, including the final callback. It discards the complete pending output if cancellation was requested before return. The development-only long-document test counts actual pinned SentencePiece tokens, exceeds the 510-token body budget, compares assembled output with separately translated chunks, checks literal whitespace and CRLF, verifies the context-loss warning and tests mid-document cancellation. The opt-in multilingual diagnostic uses five aligned project-authored sentences in English, Indonesian, Japanese, German, Norwegian Bokmal/Nynorsk and Arabic in both directions with English. Both reuse the existing installed NLLB fixture. These are diagnostic tests, not a semantic accuracy or production-readiness claim; actual execution pending.

[Build #27 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47050897917/artifacts/15693271809) (21,825,473 compressed bytes) passed all 19 native regression tests and live exact-repository search. Original NLLB smoke: 5/5, chrF2 86.501, zero structural flags. Extended en→id: 12/12, chrF2 75.923, one structural flag, no failed rows. Different corpora are not comparable. Multi-page live behavior remains unverified.

## Batched verification and model-manager reliability

The structural placeholder checker recognizes a bounded subset of numbered and unnumbered printf tokens (including width/precision, length modifiers and star arguments), simple numbered brace fields and simple brace format suffixes. It compares exact tokens; numbered/named tokens may reorder, unnumbered printf tokens retain sequence. This is not a full format-language parser or semantic validator. Hybrid placeholder-based promotion also requires no newly missing glossary entry; warning computation is reused. Model deletion prevalidates installed and partial entries before unlinking, and reports incomplete removal instead of cancellation after a deletion failure. This is not an atomic multi-file deletion. The model manager's Use selected model action explicitly selects the corresponding single-engine mode and quant/model without loading/downloading; incompatible pairs are refused. Controls are split into smaller rows, and worker/UI construction failure displays an in-window message after storage initialization. Benchmark reports individual structural warning categories, without output text. Integrated and desktop testing pending.

[Build #28 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47051648074/artifacts/15693397930) (21,823,943 compressed bytes) passed all 19 native tests, the real 816-token NLLB long-line test (two chunks, 1544 output bytes, exact assembly and cancellation), and 60/60 requests across twelve directions. Seven rows flagged. Detailed scores are in benchmarks/README.md. These small unreviewed fixtures are not representative quality benchmarks.

## Batched metric, runtime and storage refinements

Native chrF2 is checked against an independent standard-library Counter reference on 136 synthetic corpora (including combining marks, CJK, Arabic, nonbreaking whitespace, empty hypotheses, short references and randomized multi-row cases). An explicit CI diagnostic additionally compares against SacreBLEU 2.5.1 in a disposable development environment; no package is installed in the AppImage. NMT long-line budget probes use integer token IDs instead of temporary token strings; actual decode still uses exact original pieces, and the real-tokenizer diagnostic checks integer/string count parity. No decoding setting changes; speed and memory gains not yet measured. The controller rejects backend output exceeding 2 MiB and checks cancellation after verification. Verify installed reports unverified partial byte counts without hashing incomplete files. Download and GGUF import synchronize directories around publication; a post-publication sync failure reports installed but uncertain crash durability. GGUF import shares bounded descriptor verification and percentage-limited progress. No new runtime dependencies.

[Build #29 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47052756261/artifacts/15692679514) (21,811,047 compressed bytes) passed all 20 native regressions, extended and multilingual NLLB diagnostics, actual Marian download/resume/import/removal, and packaging. Six multilingual rows had structural flags, involving numerical or acronym checks; zero placeholder and line-break warnings. These are advisory checks, not verified translation errors. Actual SacreBLEU package comparison, new integrated regressions and desktop verification remain pending.

## Packaged startup checks and target profiling

Build #30 passed all 20 native tests, actual SacreBLEU 2.5.1 parity on all 136 synthetic corpora, NLLB long-document assembly/cancellation (816 tokens, two chunks), Marian resume/import/removal and packaging. [Build #30 artifact](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47054153083/artifacts/15693772378) (21,847,339 compressed bytes). No measured performance improvement claimed.

HY-MT prompt construction reuses the counted capacity for ordinary requests and writes tokens into a single vector, preserving explicit markers and the original text/tokenization options. Token-piece decoding appends raw bytes directly into bounded output, avoids temporary strings and rejects inconsistent lengths; final Unicode validation is unchanged. Standalone bounded-piece contract passed locally with exact Git hashes; licensed HY-MT inference remains unverified. No generation parameter changes.

CI now checks the extracted AppImage's actual AppRun headless startup, including rejection of an unsafe lock and recovery after permissions are restored. A separate matching target-diagnostics artifact contains a stripped native benchmark, synthetic fixtures and explicit profile script; it is not included in the AppImage. Check the [target validation instructions](docs/target-validation.md) for CPU thread sweeps, single configuration NMT/LLM/hybrid benchmarks and manual desktop acceptance. Benchmark reports process-wide user/system CPU time as well as existing RSS/latency/quality metrics. No runtime timers, new dependencies or model downloads. Local mocked profile script tests passed; actual packaged and target hardware validation pending.

## Desktop consistency and offline round-trip diagnostics

Build #31 passed all 21 native tests, actual packaged AppRun startup and unsafe-lock rejection/recovery, real NLLB inference, matched target diagnostic execution (both NLLB runs chrF2 83.613), and packaging. [AppImage](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47057602490/artifacts/15696225635) (21,844,715 compressed bytes); [optional diagnostics](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47057602490/artifacts/15694949750) (14,364,277 compressed bytes). This is Ubuntu CI, not target-device or licensed HY-MT inference verification.

Editing source text or changing the source/target language now clears previous output, alternatives and structural warnings. Swap captures the currently visible translation before changing the language selectors. Explicit Save preferences remembers the selected NMT model; format version 2 is stored at the existing Config/preferences-v1 path, with version 1 readable and NLLB selected by default for old files. Older application builds cannot parse version 2 and will use defaults; no migration or persistence happens until explicit save. GPU layers still reset to CPU. No translation text, history or license approval persisted.

The controller rejects Unicode-whitespace-only source/output and glossary phrases, discards partial text returned by a failing/cancelled engine, and checks cancellation after automatic-source resolution. Development benchmark rejects output over its 128 KiB scoring bound without aborting the entire corpus. Optional NLLB-only --roundtrip diagnostic (64 rows, source <=4096 bytes per row) translates each forward output back into the original language and reports separate chrF2, exact-match count, reverse failures and reverse latency. Round-trip agreement is not semantic accuracy and is never used to select or rewrite a production translation. See benchmarks/README.md. No new runtime dependencies, decoding changes or automatic inference. Integrated compile, real round-trip results and desktop behavior pending.

## Build #32 verification and comparative evaluation

Build #32 passed 22 native tests, packaged startup, matched diagnostics, real NLLB smoke (chrF2 86.501), extended en→id (12/12, chrF2 75.923), and NLLB back-translation (12/12 reconstructions, chrF2 77.475, three exact matches, zero reverse failures, 7068.662 ms total reverse-request time). [Preview](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47059250125/artifacts/15697251537) (21,836,548 compressed bytes); [diagnostics](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47059250125/artifacts/15697486720) (14,366,817 compressed bytes). Reconstruction metrics do not verify forward accuracy.

The benchmark now reads bounded stable regular files using the shared descriptor reader and block-wise LF splitting. Final symlinks and nonregular files are refused. An explicit --row-flags option reports 1-based row numbers and advisory categories for at most 64 synthetic rows, not source/hypothesis text. The opt-in Marian lifecycle diagnostic also compares NLLB and OPUS-MT on the same extended corpus when the existing NLLB fixture is present. Both use two threads, sequential residency and shared successful-row coverage; metrics and timing are descriptive, no automatic default changes. Separate processes remain necessary for comparable per-model peak RSS.

Model verification uses the shared bounded reader; download preflight checks the entire known partial package and aggregate remaining disk space before contacting the network. It does not prevent later same-user changes or guarantee disk space remains available. Changing catalog selection clears old model status. Standalone corpus-reader regression passed locally; integrated compilation, real comparison and desktop testing pending. No new runtime dependencies, model downloads beyond the existing explicit NMT/Marian fixtures, or decoding changes.

## Packaged Wayland validation and actual paired NMT results

Build #33 passed 23 native regression tests, NLLB inference and the live Marian download/resume/import/removal, extended corpus row flags, paired NMT comparison and matched packaging checks. [Preview](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47060666874/artifacts/15697443910) (21,849,037 compressed bytes); [diagnostics](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47060666874/artifacts/15697561435) (14,368,547 compressed bytes). The shared 12-row en→id corpus gave NLLB chrF2 75.923 / warm median 390.903 ms and Marian 71.980 / 52.579 ms on that CI host, both with complete coverage. NLLB remains default; no automatic ranking or target-device performance claim. The NLLB structural warning was row 4 (numeric). This identifies a case for review, not a confirmed semantic error.

Editing the glossary or changing the engine/model/quant now invalidates previous candidates in addition to input/language edits. Translation and dictionary-save actions reject obviously oversized GTK buffers before copying; the exact UTF-8 byte limits remain enforced by the existing validation. Busy/chooser guards run before copying. An explicit `--check-wayland` command exercises the real GTK activation, mapped Wayland window, multilingual buffers, stale-result invalidation, swap, catalog filtering, model selection, oversized-input rejection, busy controls, clear and actual serialized release/cancel completion. It does not load weights, translate user text, save settings or access the model network. Use a disposable HOME if running this diagnostic. CI opt-in [wayland-smoke] extracts the AppImage, starts private headless Weston with software rendering and traces connect/sendto/sendmsg for unexpected IPv4/IPv6 destinations during that diagnostic. No compositor or trace tools bundled, no diagnostic callbacks run during ordinary launches. Actual new diagnostic execution pending; not a GNOME/IME/clipboard, Vulkan, idle or full privacy acceptance test.

## Acceptance testing updates

Build #35 passed the packaged HOME final-state check and all 24 native regressions, including explicit Unicode line spans. The next batch preserves horizontal Unicode space separators at line edges in NMT and oversized LLM planning, leaving interior spacing and format controls alone. Native regressions and explicit NLLB/Marian live formatting checks cover Unicode blank lines and separators. New target diagnostics accept caller-supplied aligned reference corpora and an explicit synthetic-only network audit; see [target validation](docs/target-validation.md). Expanded integrated and live checks are pending. The audit does not establish full offline isolation, and timings under tracing are not comparable. No new runtime dependencies, decoding parameters or automatic operations.
