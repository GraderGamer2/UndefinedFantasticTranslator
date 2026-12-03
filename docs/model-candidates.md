# Additional model compatibility review (2026-12-03)

This is a candidate assessment, not a model admission or measured ranking.
Weights remain excluded from the AppImage. Each new adapter needs pinned
artifact provenance, exact bytes and SHA-256, model terms, tokenizer parity,
native inference and reference-based quality tests. Do not accept generic
chat models or arbitrary GGUF files.

| Family | Fit | Admission work |
|---|---|---|
| OPUS-MT / Marian | CPU-friendly bilingual models, including en→id and id→en; Apache 2.0 on the cited models | Separate source/target SentencePiece files, Marian normalization and EOS parity, direction-specific CT2 conversion, pinned artifact verification, compare both directions with NLLB |
| MADLAD-400 3B | Broad multilingual T5 encoder-decoder, Apache 2.0; higher resource cost than NLLB 600M | Verify CT2 T5 converter/model architecture, target language prefix and tokenizer, pinned quantized package, RAM and latency before admission |
| TranslateGemma 4B IT | Translation-specialized Gemma 3 family; 55-language coverage described by publisher; text-only GGUF candidates around 2.5 GB Q4 | Gemma terms/notice and usage policy, verify derived GGUF revision, exact sizes/digests, architecture and official structured translation template, CPU/Vulkan memory guard, benchmark against HY-MT |
| TranslateGemma 12B/27B | Larger weights and shared-memory pressure | Defer until 4B measurements justify admission; never auto-select a larger variant |

Official sources:
- https://huggingface.co/Helsinki-NLP/opus-mt-en-id
- https://huggingface.co/Helsinki-NLP/opus-mt-id-en
- https://huggingface.co/google/madlad400-3b-mt
- https://huggingface.co/google/translategemma-4b-it
- https://ai.google.dev/gemma/terms
- https://ai.google.dev/gemma/prohibited_use_policy
- https://opennmt.net/CTranslate2/guides/transformers.html

Community GGUF leads (not approved):
- https://huggingface.co/mradermacher/translategemma-4b-it-GGUF
- https://huggingface.co/Menterium/translategemma-4b-it-GGUF
- https://huggingface.co/42ailab/TranslateGemma-4B-GGUF

Some derivatives explicitly replace the official structured translation
template with ordinary instruction prompts. Do not adopt that shortcut:
inspect the publisher tokenizer/processor template and test exact rendered
token IDs (including control token handling and language codes) against the
pinned llama.cpp adapter. The native app must not execute repository code,
bundle a Python runtime, or require a model server. Any conversion is an
external development step, not app execution. No claims of real compatibility
until the exact quantized artifact is tested.

Existing HY-MT registry recheck: pinned publisher LFS pointers for Q4_K_M and Q8_0 match registered byte lengths and SHA-256. Q6_K current publisher LFS pointer matches too; its pinned raw pointer was unavailable during this review. This does not verify downloaded weights or actual inference.


## Pinned English-to-Indonesian Marian admission probe

Candidate: https://huggingface.co/manancode/opus-mt-en-id-ctranslate2-android
at commit 5cb634a174f7b391a2ad8c9917d21d50db3aad15 (Apache-2.0 model card;
underlying Helsinki-NLP/opus-mt-en-id also labels Apache-2.0). Approximately
78 MB repository. The candidate conversion is not yet approved. Its displayed
config explicitly disables implicit source EOS and sets decoder_start_token
to EOS; exact upstream Marian decoder/tokenizer parity needs verification.
The native probe appends source EOS once, uses separate source/target
SentencePiece files, INT8 CPU, two threads and beam 4. No NLLB language tags.
The probe rejects incomplete/unknown/control-token output and reports only
aggregate chrF2, coverage, structural flags, loading/median latency and peak RSS
on the same five illustrative references as NLLB. A successful smoke is not
proof of quality or conversion parity.

The development script fetches the exact Git commit without checkout,
extracts config/vocabulary directly from its Git blobs, cross-checks three
published SHA-256 digests against the pinned LFS pointers, downloads only
those three data assets, verifies exact pointer lengths and SHA-256, and
prints a candidate manifest for manual review. The pinned raw pointers
were inaccessible during initial research; current publisher file pages
provided the three SHA-256 values. The script fails closed if the pinned
pointers do not match. No automatic registry admission, no weights published,
no new AppImage dependency. CI's optional candidate step is independent
of the stable preview packaging and may fail without blocking the latter;
inspect the candidate step separately.

References:
- https://opennmt.net/CTranslate2/guides/opus_mt.html
- https://opennmt.net/CTranslate2/guides/transformers.html
- https://huggingface.co/Helsinki-NLP/opus-mt-en-id
- https://huggingface.co/manancode/opus-mt-en-id-ctranslate2-android/commit/5cb634a174f7b391a2ad8c9917d21d50db3aad15

Next admission gates: run probe, independently review manifest/config and
tokenizer parity against upstream; verify real reference corpus; only then
register exact verified assets and expose the optional direction-specific
adapter. Reverse direction requires a separately verified package.


### Build #15 admission probe result (2026-12-03)

CI run https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47033784862
completed successfully, including the experimental candidate step.
Verified pinned revision: 5cb634a174f7b391a2ad8c9917d21d50db3aad15.
Exact verified candidate manifest (bytes, SHA-256):

| Asset | Bytes | SHA-256 |
|---|---:|---|
| config.json | 223 | 8f6496adfc930cbfecbe8281112197705c488fab47d34b4829b06d7f478909af |
| shared_vocabulary.json | 994511 | 847ee565009741a6334e25486f5d17606505d387ab8f631a2c3752e165433c96 |
| model.bin | 74261035 | 2b9dc8ce6b00b40a9f1b08457fe0c8abe83b116eb88be5049d26242a41624a1b |
| source.spm | 795925 | e88300911c2c573ec5526777a1e84bae698d20925b82dcef9c7248bb0e537ed0 |
| target.spm | 800687 | 2a8fefe71c7f26cb0c6aa1b9f0cc0f8d18006b20fe41c547af7f25b9c8333465 |

Total: 76,852,381 bytes. Observed decoder_start_token: </s>.
Five project-authored illustrative English-to-Indonesian reference rows,
two CPU threads and beam 4, same CI runner, not a representative benchmark:

| Metric | NLLB | Marian |
|---|---:|---:|
| Successful rows | 5/5 | 5/5 |
| Structural flags | 0 | 0 |
| chrF2 | 86.501 | 77.300 |
| Median request time (ms) | 335.095 | 27.898 |
| Peak process RSS (KiB) | 745376 | 117224 |

Marian model loading alone took 109.644 ms; NLLB first request including
loading and translation took 2618.042 ms, so these are not directly
comparable. The probe's median excludes load; NLLB median includes the
first request in its five-row distribution. NLLB's earlier 83.613 score
differs from this run; cause unverified, no measured quality improvement
claimed. Neither throughput nor memory numbers establish target-device
performance. Do not select a default from five examples. The exact
candidate passed integrity and native inference gates; upstream
normalization/tokenization parity, substantive reference evaluation,
runtime adapter selection/manager integration and reverse direction
remain pending.

Runtime preview: the exact build #15 manifest is now registered for explicit experimental English→Indonesian use. The adapter and native download/verify/remove path require new CI verification. This does not assert upstream parity or representative quality; NLLB remains default.

Build #17 compiled the experimental runtime and passed all offline tests, but the live native model-manager smoke failed before inference with libcurl's maximum-file-size error. The next commit corrects redirect-sensitive size checking and extends the smoke to require an interrupted real transfer and resume. The successful build #15 development probe remains the evidence for actual Marian inference until the runtime smoke passes.

Build #18 passed the actual native Marian manager/runtime lifecycle, including cancellation after 2,986,198 partial weight bytes, HTTPS resume, SHA-256 verification, translation, release and removal. This verifies integration, not broader translation accuracy or upstream tokenizer parity. The benchmark now accepts an explicit Marian runtime choice to enable comparable evaluation.


## TranslateGemma development admission probe (2026-12-03)

Candidate: https://huggingface.co/mradermacher/translategemma-4b-it-GGUF
file translategemma-4b-it.Q4_K_M.gguf, upload commit
b89d835d2f2b802f50f3a30f1f963c7c43de4723. Publisher's current raw LFS
pointer reports 2,489,909,760 bytes and SHA-256
81200d03e843d2ec1ece6eeafe7d13cb6e5211e1fcd336ade55790b683a08330.
Pinned raw pointer retrieval was unavailable; verify it independently
before acquisition. This is the direct Google-derived repository, not the
similarly named fine-tuned TranslateGemma-4B-GGUF repository. Review the
Gemma terms and prohibited use policy. No automatic download, model
redistribution, vision projector, or runtime registration.

The official model card prescribes structured source/target language fields,
and shows greedy text generation. The public reproduction of the template
in https://github.com/ggml-org/llama.cpp/issues/19295 provides a candidate
text-only rendering, but the original gated template could not be fetched
here. Exact official processor token-ID parity is a mandatory admission
gate, not inferred from the copied template. The standalone probe compares
safe separate control/plain spans against full trusted synthetic prompt
tokenization and against four official-processor reference token lists.
If any differ, it refuses inference. The source phrases are fixed fixtures,
not arbitrary user text. The model file is verified in full before even
vocabulary-only loading. The optional CPU-only phase checks memory headroom,
uses fresh contexts, greedy generation and bounded output; reports
illustrative chrF2, structural flags, load/inference time and peak RSS only.
No candidate weights are fetched in CI.

Obtain an authorized local processor snapshot of google/translategemma-4b-it
at 10042cb0e6e7fdce748996a71dc3dc432a4e0c89, verifying its upstream origin
and file integrity independently. In a separate development environment
with Transformers/PyTorch installed (not application dependencies):

    python3 -B tools/export_gemma_reference.py --accept-gemma-terms --verified-processor-dir /private/google-processor --output /private/gemma-reference.ids

This uses local_files_only and disables remote code, loads only the
processor, and exports token IDs for fixed English/Indonesian/German/Japanese
fixtures. The header is a caller attestation, not proof of the processor
snapshot provenance. Record the actual processor and Transformers versions
with the results. Verify the candidate's pinned pointer, review terms, and
supply the exact local file explicitly:

    ./build/uft_gemma_probe --accept-gemma-terms --tokenizer-only /private/translategemma-4b-it.Q4_K_M.gguf /private/gemma-reference.ids
    ./build/uft_gemma_probe --accept-gemma-terms --cpu-inference /private/translategemma-4b-it.Q4_K_M.gguf /private/gemma-reference.ids

No generic chat template, remote model code, server or Python runtime in
the AppImage. Actual processor parity, candidate inference, broader language
coverage, quality, arbitrary-text safe prompt behavior and Vulkan testing
are still unverified. Four synthetic references cannot establish quality.
