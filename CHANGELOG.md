# Changelog

## 2026-12-03 — Initial foundation (unreleased)

- Established repository and preserved full development handoff in AGENTS.md.
- Added C++23 core, engine contract, request/result/capability/resource types, and single-job cancellation-aware worker.
- Added owner-private storage directories and environment redirection for XDG, temporary downloads, Mesa and Hugging Face caches. No translation history, inference, or network code.
- Added native GTK4 Wayland graphical shell; language and mode selections do not imply model availability. Translation attempts fail explicitly until engines exist. Cancel is disabled until worker/UI integration.
- Added CMake Zen 3 flags, release IPO/LTO, section collection, tests, and a manual/push CI build definition.
- Added roadmap, architecture, README and pending-license notice.

### Verification
- Debian 13 development sandbox, GCC 14.2: core and test sources compiled with C++23, Zen 3, O3, LTO, visibility and linker section collection; 30 consecutive test iterations passed.
- Headless CMake/Ninja release build (UFT_BUILD_GUI=OFF) succeeded; CTest core_contracts passed (1/1). The staged Git blobs for core, tests and CMake matched the locally tested files exactly.
- GUI not compiled locally: GTK4 development headers absent. CI and actual GNOME/Wayland launch are unverified at time of this entry.
- Idle worker uses a blocking condition-variable wait; no measured desktop wakeup, power, GPU or translation quality results.
- No inference engines, real translation, AppImage, settings persistence, model registry or downloads yet. No release published.
