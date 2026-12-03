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
