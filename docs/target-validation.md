# Debian 13 GNOME Wayland acceptance and target profiling

This separate development-only bundle contains the native benchmark, fixed
synthetic en/id reference sentences, a profile script and the exact matching
AppImage SHA-256. It is not included inside the application. Verify the
downloaded artifacts come from the same trusted GitHub Actions run and
check their integrity before executing. Do not execute unknown AppImages.
The script checks the matching AppImage hash, extracts its bundled libraries
to a private temporary directory, runs the benchmark with those libraries
and removes the extraction on exit. A crash or SIGKILL may leave temporary
files. It does not use FUSE, download weights, alter settings, or start the
GUI. The benchmark uses the normal application model storage and instance
lock: close the translator first. Accept applicable model terms only if
eligible; HY-MT excludes the EU, UK and South Korea. Install verified models
separately through the application before running these diagnostics.

## CPU sweep (NLLB)

From the extracted diagnostics folder:

    chmod +x uft_benchmark
    bash profile-target.sh --accept-model-terms /path/to/UndefinedFantasticTranslation-preview-x86_64.AppImage

Sequential fresh processes at 1, 2, 4, 8 and 16 threads (up to available
logical CPUs). Only the five project-authored en/id smoke rows. Report
exact output fingerprint, per-category advisory warnings, chrF2, first
request/median/warm median latency, process peak RSS and user/system CPU
time. These include loading and verification overhead; CPU times are
process-wide, not power or energy measurements. No automatic setting
change. Warm median excludes first request, not a pure decoder measurement.
Same score does not establish semantic equality; compare fingerprints and
flags. Do not compare runs across differing CPUs/ISAs/model versions.

## Explicit single configuration

    bash profile-target.sh --accept-model-terms /path/to/preview.AppImage --single nmt 4 Q4_K_M 0 marian-en-id

For an eligible user with the exact registered HY-MT model installed:

    bash profile-target.sh --accept-model-terms /path/to/preview.AppImage --single llm 8 Q4_K_M 0 nllb
    bash profile-target.sh --accept-model-terms /path/to/preview.AppImage --single hybrid 8 Q4_K_M 0 nllb

Explicit experimental Vulkan offload uses the same command with a nonzero
GPU layer count. Start with CPU. The runtime's reported-memory guard cannot
guarantee safety on shared-memory hardware. The benchmark enforces the
application's registered model, device and layer restrictions. It never
downloads a model. CPU and GPU inference are not yet proven on the target
device. Each process has a 600-second timeout; timeout is a failure, not a
result. NMT fingerprints are only for the public synthetic fixture, not
private translations.

## Manual desktop acceptance checklist

- Verify the AppImage checksum, run it on Debian 13 GNOME Wayland and
  confirm the window opens. Do not infer target ABI compatibility from the
  Ubuntu CI runner. Test the explicit --check-startup command as needed.
- Use synthetic English, Indonesian, Japanese and Arabic text; verify
  input method composition, cursor movement, selection, clipboard, RTL
  presentation and language swap. Test a long document with blank lines.
- Open model manager, filter and select models, verify/import an eligible
  local package, cancel a transfer and resume; confirm status is truthful.
- Test busy controls, cancel, close during translation, release models and
  subsequent reload. Check GUI and model memory while loaded and after
  release. Test idle with no model and with retained model separately.
- For private dynamic privacy checks, trace the trusted process and
  children with local strace, separately for startup, idle, inference,
  explicit download and shutdown. Inspect file/network syscalls; distinguish
  AF_UNIX desktop/IME/portal sockets from internet connections. Use only
  synthetic text, keep traces private and do not upload raw traces. Trace
  overhead invalidates latency measurements. Check filesystem changes under
  the home directory including caches created by host services. Do not
  assert zero network or writes just because the application code has no
  telemetry. Do not disable OS services to make a test pass.
- Check target CPU/RSS, temperature and GPU utilization with local system
  tools if available; record model/quant/threads/layers and load state.
  Never treat utilization as a measurement of wattage. No forced GPU stress,
  clock changes or unverified power optimizations.

Share aggregate synthetic benchmark output and specific failure descriptions
only if desired. Actual target measurements and manual acceptance remain
outstanding. The app will not collect or upload them automatically.

## Explicit model-free Wayland GUI diagnostic

Run a trusted preview with `--check-wayland` in a disposable private HOME under an existing Wayland session, or use `bash scripts/check-wayland-ui.sh /path/to/trusted.AppImage` from the source checkout with Weston, dbus-run-session and strace installed. The CI script extracts to temporary storage, uses a private runtime socket and headless kiosk shell with software rendering, runs the actual packaged window and checks synthetic widget state plus serialized worker release/cancel delivery. It does not load models, write preferences, or perform inference. It traces only connect/sendto/sendmsg in the application and children, failing on decoded IPv4/IPv6 destination addresses. This does not cover all possible networking mechanisms, inherited descriptors, external services, full filesystem writes, true idle, rendering correctness, clipboard exchange or physical keyboard/IME input. The compositor and trace tools are development-only. Build #34 passed the UI, worker and limited network checks. The explicit CI smoke is now blocking when selected. The expanded check inspects final disposable HOME state, rejects entries outside the application root and unexpected preferences/dictionary persistence. It does not detect transient writes or writes outside HOME; actual expanded execution is pending. Any failure must be inspected before claiming coverage.

References: https://docs.gtk.org/gtk4/wayland.html and https://manpages.ubuntu.com/manpages/noble/man5/weston.ini.5.html .

## Custom aligned reference corpus (development-only)

From the extracted matching diagnostics folder, with authorized local models and reference data:

    bash profile-target.sh --accept-model-terms /path/to/preview.AppImage --single nmt 4 Q4_K_M 0 nllb --corpus ja en /path/to/source.txt /path/to/reference.txt

The same form accepts compatible LLM/hybrid configurations. Each file must be a regular non-symlink, UTF-8 LF-aligned reference corpus within the native reader's 8 MiB/file, 128 KiB/row and 10,000-row limits. Row alignment and provenance are the caller's responsibility; see benchmarks/README.md and the offline FLORES exporter in the source tree. The wrapper runs one configuration, uses a 7200-second timeout, does not emit a translation fingerprint for custom inputs, and never acquires weights or corpora. Native scores/coverage and process resource metrics are aggregate; no text is printed. A timeout or incomplete result is a failure, not a valid complete score. Use public/authorized data and retain dataset version and split separately.

## Explicit synthetic inference network audit

    bash profile-target.sh --audit-network --accept-model-terms /path/to/preview.AppImage --single nmt 4 Q4_K_M 0 nllb

Requires strace (development tool only). This option is incompatible with custom corpora and CPU sweeps. It traces the benchmark command and its descendants, not extraction or GUI, rejects IPv4/IPv6 socket attempts and decoded destinations, and removes the raw trace on normal exit. It is limited to socket/connect/sendto/sendmsg/sendmmsg, not full network isolation or all filesystem effects. It also fails if the benchmark fails. Do not compare traced latency/CPU values with untraced results. CI exercises this mode separately from the untraced matched benchmark. Full target acceptance remains necessary; expanded run pending.

## HY-MT generation lifecycle (explicit installed-model diagnostic)

Only if you have independently accepted applicable HY-MT model terms and may use the registered model in your jurisdiction, install the exact model through the app or verified local import, close the GUI, and use the matching trusted bundle:

    bash profile-target.sh --llm-lifecycle --accept-model-terms /path/to/preview.AppImage --single llm 4 Q4_K_M 0 nllb

The nllb selector is the unused NMT choice in LLM-only mode; no NMT weights are needed. Start with CPU (GPU layers 0). A later separately requested supported Vulkan configuration may be tested with nonzero layers after CPU passes and checking shared-memory headroom. The existing conservative GPU device and memory guards remain in force; no GPU stability guarantee. This diagnostic uses fixed public English→Indonesian text, never prints translation text, checks cancellation before work, initial generation, cancellation after a nonterminal generation progress event, recovery and release/reload, and measures process CPU time over a 500 ms retained-model interval. It does not certify semantic accuracy, GPU idle or peak memory. No custom corpus, network trace or sweep in this mode. Timings are not comparable to normal corpus throughput. Use normal matched single-configuration benchmarks and the separate hybrid mode for comparative quality. No model download, automatic license acceptance or changes to inference settings. CI tests only missing-weight failure, not positive real HY-MT execution. Actual target execution remains pending.

The next diagnostic bundle also reports development-only corpus BLEU-4 (13a, exp, case-sensitive, single reference, fixed order) on supported Latin-script targets. For Arabic/CJK targets use chrF2; BLEU is explicitly unavailable for those tokenizations. Score only complete matched corpora, record the metric signature and treat lexical similarity as evidence, not semantic correctness. Local independent differential checks passed; integrated and external package parity pending.

## Explicit real NLLB Wayland GUI lifecycle (preview-only)

From the source checkout, with Weston, dbus-run-session and strace and an eligible local registered NLLB package:

    bash scripts/check-wayland-ui.sh /path/to/trusted.AppImage --accept-noncommercial-license /path/to/nllb-200-distilled-600M-ct2-int8

The script copies only four known model data assets into owner-private temporary storage (may require another ~630 MB of disk), starts a private headless software-rendered Weston session, and runs the actual packaged GTK/worker callbacks using fixed public synthetic English→Indonesian input. It does not modify the original model or download any file. Explicit model terms acceptance is required; CI reuses the existing verified NLLB fixture. The diagnostic checks real repeated-line translation, main-context progress, cancellation/no displayed partial output, recovery, release without clearing output, reload and control state. Cancellation can race completion; this is not a benchmark of interrupt latency. Both model-free and real-model modes trace socket/connect/sendto/sendmsg/sendmmsg in the application and descendants, rejecting decoded IPv4/IPv6 socket creation or destinations, and check final disposable HOME state. The trace excludes compositor/host services, other mechanisms, transient filesystem writes and paths outside HOME. The headless test is not actual GNOME, physical IME, clipboard exchange or GPU verification. The normal app launch does not execute the diagnostic. Local shell mock cases passed; integrated compile and real GUI execution remain pending.

Build #39 verified actual NLLB translation/progress, cancellation delivery, recovery and model release/reload in the packaged headless Wayland GUI. Both diagnostic modes passed the limited socket/destination and disposable HOME final-state checks. See https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47078430666 . This closes the CI test gate for these exercised paths, not physical GNOME, IME/clipboard, complete filesystem/privacy, true idle, or target Vulkan validation.

## First-test handoff
See [first-test.md](first-test.md) (FIRST-TEST.md in the diagnostic bundle). The consolidated opt-in CI check uses Debian 13 slim with runtime packages and the matching packaged binary/libraries and verified NLLB fixture, with container networking disabled during startup and inference. It is a userspace ABI check on CI hardware, not Debian GNOME, FUSE, physical iGPU or exhaustive network isolation proof. Build #41 passed the actual Debian 13 packaged startup and network-disabled NLLB check; five-row chrF2 86.501 / BLEU 78.223, same scores as the CI host run. See https://github.com/GraderGamer2/UndefinedFantasticTranslator/actions/runs/47081646429 . Container image ID sha256:38c30e18367a4145c59f8a4e02ad5910d710ef4b15df343d7125f22925828a4f. The bundle records the source commit and includes all existing synthetic smoke/extended fixtures. The physical target remains untested.

## First desktop feedback revision
The next preview adds a lazy modal Models window with dedicated NMT and LLM tabs. The opt-in model-free Wayland contract exercises actual Models/Swap button signals, initial NLLB selection and missing-file hint, license guard, tab switch and filter consent reset, independent hybrid model selection and busy-window close/cancel behavior. It also tests resolved/empty/ambiguous auto-source swap and Marian reverse fallback. Controller auto-source metadata tests are included. Local GTK development headers/Weston unavailable; actual integrated CI and target desktop confirmation pending. No automatic transfers, persistent logging, or new dependencies.

## HY-MT CPU loader correction and automatic acceleration
The pinned loader rejects split NONE with main_gpu=0 and an empty list. The corrected helper sets main_gpu=-1 for CPU; a model-free regression checks the actual native loader gets past device selection. The GUI now defaults to Automatic; check LLM CPU only to override. Memory-based heuristic selects at most 16 layers on recognized integrated Radeon 680M/Rembrandt; unknown or insufficient budgets use CPU. Recoverable GPU load/context/decode failures retry once on CPU, session-local fallback latch. Fatal driver failures cannot be recovered in-process. Actual licensed weights remain a target test. The matched diagnostic wrapper accepts auto instead of explicit GPU_LAYERS for LLM or hybrid; explicit 0 remains CPU-only. The lifecycle diagnostic reports the chosen backend after successful first generation and its failure category if loading fails. No new runtime log or persistent reporting.
