# Runtime privacy and dependency audit (initial source and CI review)

Reviewed build #22 (run 47041874174), app source and pinned llama.cpp
c0d04303400e64a798506e3f2342940ae268db15. This is not a complete dynamic
privacy audit or Debian 13 compatibility certification.

## Logging and network

- The runtime llama_log_set no-op callback is also forwarded to ggml_log_set
  by pinned src/llama-impl.cpp. CT2 uses LogLevel::Off; Storage disables
  oneDNN verbosity and configures passive OpenMP waiting. These are source
  controls, not proof that every dependency or driver is silent.
- Runtime model manager explicitly calls libcurl for search/download only;
  HTTPS-only transfer, no implicit inference network calls, no remote code.
  User-clicked license links may launch an external browser. Desktop portals,
  host DNS/proxy configuration and other host services are outside the app's
  direct control.
- No application telemetry uploader or persistent translation history in
  inspected paths. Errors and progress are returned to the GUI. Development
  probes and CI diagnostics intentionally output aggregate test results.
- XDG cache/config/data/state, TMPDIR, Hugging Face and Mesa shader cache
  paths are redirected under the private application root before GTK init.
  AppImage mounting/extraction, runtime sockets, font/IME/portal services
  and host-driver caches must be checked dynamically. Do not redirect
  XDG_RUNTIME_DIR or disable portals just to force these under the root.

## Dependencies

Build #22's ldd report showed bundled CT2, oneDNN, SentencePiece and CLD2,
with protobuf-lite bundled when linked. llama.cpp is statically linked.
Host GTK, GLib, Vulkan loader, libcurl, glibc, libstdc++, graphics/font/
accessibility dependencies remain. Host GTK transitively links libX11,
libXi, libXext, libxcb and related libraries; the app restricts GDK to
Wayland and does not implement X11 calls. This is not a zero-X11-library
binary. Removing these host libraries from the user's desktop or replacing
GTK is not part of this change. Ubuntu 24.04 ldd resolution does not prove
Debian 13 ABI compatibility; host libcurl/GTK/Vulkan and all bundled SONAMEs
need target launch verification. Model licenses are separate from code
licenses. Application LICENSE is still a placeholder awaiting owner choice.

## Remaining dynamic acceptance checks

On Debian 13 GNOME Wayland, with an authorized local model, trace startup,
idle, translate, cancel, release, import and download separately using
strace (file/network/process syscalls) and process CPU/RSS measurements.
Keep traces private outside the repository; redact paths and test text
before sharing. Confirm no unexpected persistent writes, no network
during inference/idle, no periodic app timers, and correct clipboard/IME.
Use synthetic phrases rather than private documents. Capture actual CPU
and GPU resource behavior on the target Ryzen/Radeon hardware. Do not
claim full privacy or performance compliance from CI alone.

Pinned logging source:
https://github.com/ggml-org/llama.cpp/blob/c0d04303400e64a798506e3f2342940ae268db15/src/llama-impl.cpp
Build:
https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47041874174

## Model-free Wayland trace diagnostic

Added opt-in CI script to run the packaged UI contract under private headless Weston and inspect traced connect/sendto/sendmsg destinations. It rejects decoded AF_INET/AF_INET6 destination addresses during the bounded model-free diagnostic; local AF_UNIX Wayland and session IPC are expected. Raw traces remain in temporary storage and are removed after normal exit; no trace tools or ordinary-runtime logging added. This is not exhaustive network isolation or proof of no data transfer, and excludes model inference, download, longer idle, other syscalls, external desktop services and actual target hardware. Build #34 passed all three reported checks (UI contract, worker delivery, limited IPv4/IPv6 destination check).

The next opt-in check additionally inspects the final disposable HOME for entries outside the single application root and unexpected preferences/dictionary persistence; it clears inherited XDG storage overrides before launching the test session. This is a final-state check, not a syscall audit: transient writes, paths outside HOME and host service behavior remain outside its coverage. A selected smoke now fails CI if any assertion fails. Expanded execution pending.

Build #35 passed the disposable HOME final-state check. The next separate matched-library benchmark option, --audit-network, traces socket creation and decoded destinations in connect/sendto/sendmsg/sendmmsg for one synthetic inference configuration, including descendant threads/processes. It rejects attempted AF_INET/AF_INET6 socket creation or decoded destinations, permits local IPC, propagates benchmark failure and removes the private raw trace on normal exit. It does not trace AppImage extraction, all networking mechanisms, inherited descriptors, external services, full filesystem activity or interactive GUI inference. No traces are uploaded. Use only public synthetic inputs; actual packaged run pending. See docs/target-validation.md and https://man7.org/linux/man-pages/man1/strace.1.html .

Build #36 passed the matched-library synthetic NLLB inference IPv4/IPv6 socket/destination check and live NMT formatting regressions. This is limited to the traced process and selected syscalls; real LLM/hybrid and full target filesystem/network acceptance remain open. The new explicit LLM lifecycle diagnostic measures retained process CPU time, not GPU power or absence of all wakeups; it uses no persistent log or network acquisition. Actual authorized model execution remains pending.

The next explicit headless Wayland smoke adds real NLLB inference through the packaged GUI, including worker cancellation/recovery and model release/reload. Both test modes now reject decoded IPv4/IPv6 socket creation as well as selected destination syscalls (socket/connect/sendto/sendmsg/sendmmsg); a missing/unreadable trace fails. The existing final disposable HOME assertions apply to both modes. Fixture copies and temporary traces are removed by the external development script on normal exit; no production runtime logging or polling added. Shell mocks passed; actual GTK/model execution pending. Scope remains limited: not exhaustive network isolation, transient write or external service auditing, not target GNOME or Vulkan acceptance.

Build #39 passed both model-free and installed-NLLB packaged GUI limited IPv4/IPv6 socket/destination traces and disposable HOME final-state checks, including actual translation lifecycle. See https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47078430666 . These checks cover the selected traced syscalls and final disposable HOME, not transient writes, paths outside HOME, host services, all network mechanisms, physical GNOME or authorized LLM/Vulkan execution.

The consolidated preview passed its Debian 13 userspace check in build #41 (https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47081646429): model acquisition and container preparation occur outside the test; packaged startup and NLLB inference run with container networking disabled and read-only input mounts, as the CI user without added capabilities. This is a bounded test, not a production sandbox or full dynamic privacy audit. No runtime Docker dependency.

First desktop feedback revision: model manager is now a lazily constructed modal window, using the existing serialized worker and explicit license consent. Initial window/list creation reads no remote service; quick selected-model path presence is local, not verification. Search/download remains explicitly initiated. No new timers or persistent state format; family switching and closing reset consent. Expanded model-free Wayland diagnostic and actual target UI pending.

Automatic acceleration revision: hardware/available-memory queries occur on demand when loading the selected model; /proc/meminfo and ggml's device-memory query are local, no automatic model acquisition or idle polling. Loader errors are reduced to fixed categories while the synchronous load is active, no raw library log text retained/emitted. Session-only GPU fallback latch and CPU override; no persistent format change. Native loader regression uses an intentionally absent file; no HY-MT weights or network use. Actual target driver and model verification pending.
