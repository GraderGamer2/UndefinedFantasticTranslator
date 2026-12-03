# First desktop test — development preview

Download the preview and (optionally) target diagnostics ZIPs from the same successful [Actions run](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/workflows/build.yml). Artifacts expire after 14 days. Do not mix files from different builds.

Verified first-test preview: [build #41](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47081646429), [AppImage ZIP](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47081646429/artifacts/15705389595), [matching diagnostics ZIP](https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47081646429/artifacts/15706158393). Source commit `0c8b9f7d45f09235d75d47917c9292cfe3e7e574`. All selected CI acceptance checks passed, including Debian 13 network-disabled userspace NLLB inference. Physical desktop, authorized LLM/hybrid and Vulkan are still unverified.

## Start the app

Extract the preview ZIP. In its directory run:

    sha256sum -c UndefinedFantasticTranslation-preview-x86_64.AppImage.sha256
    chmod +x UndefinedFantasticTranslation-preview-x86_64.AppImage
    ./UndefinedFantasticTranslation-preview-x86_64.AppImage

If the checksum fails, do not run the file. A Debian 13 GNOME session already provides many dependencies. If missing, use the distribution packages libgtk-4-1, libcurl4t64, libvulkan1, libgomp1, ca-certificates. If the AppImage cannot mount, try --appimage-extract-and-run (extra temporary disk space); inspect the actual error first. No Python or local server. Host graphics dependencies are not bundled. See https://packages.debian.org/trixie/libgtk-4-1 and https://packages.debian.org/trixie/libcurl4t64 .

## Test in this order

1. Click **Models — download / select** (build #42 or later). Choose the NMT tab, select NLLB INT8 (about 630 MB), review the noncommercial license, affirm it if eligible, then click Download / resume selected model. No search required. Verify installed and click Use selected model for translation. Model weights are not bundled.
2. Choose English → Indonesian, NMT only, default 8 CPU threads and Translate. Try a few lines, blank lines, Japanese/Arabic rendering, copy, language swap, cancel and release models. Try the experimental Marian adapter separately for English → Indonesian.
3. If eligible under HY-MT's terms, explicitly install its official Q4_K_M variant. The next revision defaults to Automatic acceleration; test LLM-only before hybrid. The old build #42 has a CPU loader configuration bug and manual layer control; use the corrected build when CI passes. No restricted weights are acquired by CI. Hybrid loads models sequentially and compares raw candidates; it does not guarantee semantic correctness.
4. Automatic selects a conservative offload only if the detected Radeon 680M and memory budgets allow it. Check LLM CPU only if you prefer CPU or encounter a driver problem. Recoverable GPU load/context/decode failures retry on CPU once; driver hangs/crashes are not recoverable inside the app. Actual backend/layers appear in the translation checks. No automatic quantization change.
5. Close the GUI before running the matching diagnostic benchmark. In the extracted diagnostics folder, run:

       chmod +x uft_benchmark
       bash profile-target.sh --accept-model-terms /absolute/path/to/preview.AppImage --single nmt 4 Q4_K_M 0 nllb

   Replace the path with the actual verified AppImage. For authorized HY-MT CPU lifecycle testing:

       bash profile-target.sh --llm-lifecycle --accept-model-terms /absolute/path/to/preview.AppImage --single llm 4 Q4_K_M auto nllb

   Then optionally test hybrid with --single hybrid 4 Q4_K_M 0 nllb. Read the included README for CPU sweeps, custom aligned corpora, and network audit. Use public synthetic phrases only when sharing diagnostic output.

## Report only what you observe

Record build number, engine/model/quant, thread and layer settings, whether the app opened and completed translation, approximate idle and inference memory, and any error shown. No automatic reporting or persistent logging is enabled. Do not post private text, raw traces, or model files. Physical GNOME clipboard/IME, real HY-MT and hybrid, Vulkan stability and target performance remain acceptance requirements; representative licensed references and the application license choice are separate release requirements. No production release or license is implied.
