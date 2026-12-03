# Foundation architecture

The C++ core is toolkit-independent. Engine defines the common inference contract, including capability reporting, load/unload, resources, progress and cancellation. Controller dispatches requests to the requested backend; hybrid currently fails explicitly. Worker serializes one job, sleeps on a condition variable and requests cooperative cancellation. Real engines must check the stop token. A GUI completion must be marshaled to the GTK main context and must not destroy its worker from the worker thread.

GTK4's C API is used because correct bidirectional text, shaping, IME and Wayland clipboard integration require mature implementations. It is a native toolkit, not Electron/browser infrastructure. GDK is restricted to Wayland at runtime; the system GTK library may still contain unused X11 code. Revisit footprint and dependency cost after measurement rather than attempting to reimplement Unicode text editing prematurely. Toolkit animations and cursor blink are disabled; no app polling or periodic timers are present. Library/compositor idle activity must be measured.

The GUI is currently a shell without engines. It validates requests synchronously only because the controller has no engine. Before enabling inference, connect the worker, cancel button and main-context completion with safe lifetime management. Language labels are UI choices, not a compatibility claim.

Storage uses owner-only directories and rejects symlink/non-private directories. XDG caches, config, data, state and temporary paths are redirected process-locally before toolkit initialization. XDG_RUNTIME_DIR is left intact for Wayland. Environment redirects are not a filesystem sandbox; later audit all runtime opens/writes (including library font and shader caches). Initialization fails closed with a nonzero status; a user-friendly safe startup error is pending. No app network code or persistent logging exists.

Initial upstream references:
- [GTK Wayland backend](https://docs.gtk.org/gtk4/wayland.html), [GTK runtime configuration](https://docs.gtk.org/gtk4/running.html).
- [CMake CheckIPOSupported](https://cmake.org/cmake/help/latest/module/CheckIPOSupported.html).
- [CTranslate2 installation](https://github.com/OpenNMT/CTranslate2/blob/master/docs/installation.md), [quantization](https://github.com/OpenNMT/CTranslate2/blob/master/docs/quantization.md). CPU oneDNN/INT8 are candidates, not integrated dependencies.
- [llama.cpp](https://github.com/ggml-org/llama.cpp): future integration must pin an audited revision and verify Vulkan and model-specific templates.
