# UndefinedFantasticTranslation

An early-stage, native, offline-first translation application for Debian 13 GNOME Wayland on the AMD Ryzen 7 7735HS / Radeon 680M. The repository name is UndefinedFantasticTranslator; the application and storage root use UndefinedFantasticTranslation.

**Current milestone: experimental NMT preview.** CTranslate2/SentencePiece inference source and an asynchronous GUI are implemented; the new build and real-model quality are not yet verified. Only the registered NLLB-200 INT8 package is supported. LLM, automatic language detection, built-in model browser and hybrid translation are pending. No models are bundled or downloaded automatically.

## Preview build and model setup

The Actions workflow builds an x86-64 AppImage targeting Zen 3 and Debian 13 GNOME/Wayland, using Ubuntu 24.04 as the compiler baseline. The artifact is a development preview, not a published release. Download the artifact from the successful workflow, extract the ZIP, verify the accompanying SHA-256 file, then make the AppImage executable. The preview intentionally uses the host GTK4/Wayland and system graphics stack; portability beyond the target Debian desktop is not claimed.

Install the [experimental noncommercial NLLB model](https://huggingface.co/osa911/nllb-200-distilled-600M-ct2-int8) explicitly (about 630 MB). The package inherits Meta's CC BY-NC 4.0 license. Read the [original model card](https://huggingface.co/facebook/nllb-200-distilled-600M) and its limitations before accepting:

```sh
bash scripts/fetch-test-model.sh --accept-noncommercial-license
```

This optional setup script downloads only four data files from a pinned revision and checks their SHA-256 hashes before installation. No Python or executable model code is involved. The app verifies the same files when loading the model, and never performs a network request. Select explicit languages; model loading is lazy. Long lines exceeding 510 SentencePiece tokens fail rather than truncating. Beam search cancellation takes effect after the current segment/model operation. The initial NMT model is retained until exit by default. Choose CPU threads (1–16, default 8) and optionally uncheck Keep model loaded to release the model after the next translation. These controls are session-local. No claim of benchmarked quality is made.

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
