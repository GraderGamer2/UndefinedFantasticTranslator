# UndefinedFantasticTranslation

An early-stage, native, offline-first translation application for Debian 13 GNOME Wayland on the AMD Ryzen 7 7735HS / Radeon 680M. The repository name is UndefinedFantasticTranslator; the application and storage root use UndefinedFantasticTranslation.

**Current milestone: foundation, not a functioning translator.** The graphical shell exposes source/target text, languages, mode selection, swapping, clear and copy. It explicitly reports that engines are unavailable. NMT, LLM, language detection, model downloads, hybrid verification and AppImage packaging are not yet implemented. No models are bundled or downloaded automatically.

## Build (Debian 13)

```sh
sudo apt install build-essential cmake ninja-build pkg-config libgtk-4-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/UndefinedFantasticTranslation
```

Wayland is required for the GUI. The release build explicitly targets Zen 3 with IPO/LTO and section garbage collection; use `-DUFT_ZEN3=OFF` for testing on another x86-64 CPU. To test without GTK, configure with `-DUFT_BUILD_GUI=OFF`. No Python or local web server is required at runtime.

The application initializes only `~/.UndefinedFantasticTranslation/` for its own persistent state, with owner-private directories, redirects configurable caches before toolkit initialization, and has no history, network or persistent logging implementation. The filesystem and idle behavior of third-party libraries still require on-device auditing.

## Development

- [AGENTS.md](AGENTS.md): full authoritative handoff and constraints.
- [ROADMAP.md](ROADMAP.md): implementation status and acceptance gates.
- [CHANGELOG.md](CHANGELOG.md): changes and evidence, including known limitations.
- [docs/architecture.md](docs/architecture.md): initial architecture and dependencies.

License selection is pending the repository owner's decision; see [LICENSE](LICENSE).
