#include "core.hpp"
#include <cstdlib>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <cerrno>

namespace uft {
namespace {
Result failure(std::string s) { Result r; r.error = std::move(s); return r; }
Result cancelled() { Result r; r.cancelled = true; return r; }
void private_dir(const std::filesystem::path& p) {
    if (::mkdir(p.c_str(), 0700) != 0 && errno != EEXIST)
        throw std::runtime_error("Cannot create application storage.");
    struct stat st{};
    if (::lstat(p.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != ::geteuid() || (st.st_mode & 0077) != 0)
        throw std::runtime_error("Application storage must be a private, owned directory, not a symbolic link.");
}
void env(const char* key, const std::filesystem::path& value) {
    if (::setenv(key, value.c_str(), 1) != 0) throw std::runtime_error("Cannot configure application environment.");
}
}
Result Controller::translate(const Request& r, std::stop_token stop, const Progress& progress) const {
    if (stop.stop_requested()) return cancelled();
    if (r.text.find_first_not_of(" \t\r\n") == std::string::npos) return failure("Enter source text.");
    if (r.source.empty() || r.target.empty() || r.target == "auto") return failure("Select a target language.");
    if (r.source == r.target) return failure("Source and target languages must differ.");
    if (r.mode == Mode::hybrid) return failure("Hybrid translation is not implemented yet.");
    auto* engine = r.mode == Mode::nmt ? nmt_ : llm_;
    if (!engine) return failure("This translation engine is not available in the foundation build.");
    try {
        // This integrated GPU shares memory with the CPU. Keep at most one engine resident.
        if (r.mode == Mode::nmt && llm_) llm_->unload();
        if (r.mode == Mode::llm && nmt_) nmt_->unload();
        auto result = engine->translate(r, stop, progress);
        return stop.stop_requested() ? cancelled() : std::move(result);
    } catch (...) { return stop.stop_requested() ? cancelled() : failure("Translation engine failed."); }
}
Worker::Worker(const Controller& c) : controller_(c), thread_([this](std::stop_token s) { run(s); }) {}
Worker::~Worker() { cancel(); thread_.request_stop(); cv_.notify_all(); thread_.join(); }
bool Worker::submit(Request r, Completion complete) {
    return submit_operation([this, request=std::move(r)](std::stop_token stop){return controller_.translate(request,stop);},std::move(complete));
}
bool Worker::submit_operation(Operation operation, Completion complete) {
    if (!operation || !complete) return false;
    std::lock_guard lock(mutex_);
    if (busy_) return false;
    cancellation_ = std::stop_source{};
    pending_.emplace(Job{std::move(operation), std::move(complete), cancellation_.get_token()});
    busy_ = true;
    cv_.notify_one();
    return true;
}
void Worker::cancel() {
    std::stop_source s;
    { std::lock_guard lock(mutex_); s = cancellation_; }
    s.request_stop();
}
void Worker::run(std::stop_token stop) {
    for (;;) {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, stop, [this] { return pending_.has_value(); });
        if (stop.stop_requested()) return;
        auto job = std::move(*pending_);
        pending_.reset();
        lock.unlock();
        Result result;
        try { result = job.operation(job.stop); }
        catch (...) { result = failure("Operation failed."); }
        lock.lock();
        if (job.stop.stop_requested()) result = cancelled();
        busy_ = false;
        lock.unlock();
        // Client completion must not throw or destroy the worker from this thread.
        try { job.complete(std::move(result)); } catch (...) { /* no persistent diagnostics */ }
    }
}
Storage::Storage(const std::filesystem::path& home) {
    if (!home.is_absolute() || !std::filesystem::is_directory(home)) throw std::runtime_error("Invalid home directory.");
    root_ = home / ".UndefinedFantasticTranslation";
    private_dir(root_);
    for (auto dir : {"Models", "Models/NMT", "Models/LLM", "Cache", "Cache/tmp", "Cache/HuggingFace", "Dictionaries", "Tokenizer", "Shaders", "Config", "Data", "State"})
        private_dir(root_ / dir);
}
void Storage::redirect_caches() const {
    env("XDG_CACHE_HOME", root_ / "Cache"); env("XDG_CONFIG_HOME", root_ / "Config");
    env("XDG_DATA_HOME", root_ / "Data"); env("XDG_STATE_HOME", root_ / "State");
    env("TMPDIR", root_ / "Cache/tmp"); env("MESA_SHADER_CACHE_DIR", root_ / "Shaders");
    env("HF_HOME", root_ / "Cache/HuggingFace"); env("HF_HUB_CACHE", root_ / "Cache/HuggingFace/hub");
    env("HUGGINGFACE_HUB_CACHE", root_ / "Cache/HuggingFace/hub");
    env("HF_HUB_DISABLE_TELEMETRY", "1"); env("DO_NOT_TRACK", "1");
    // OpenMP workers should block rather than spin after inference.
    env("OMP_WAIT_POLICY", "PASSIVE"); env("GOMP_SPINCOUNT", "0");
    env("DNNL_VERBOSE", "0"); env("ONEDNN_VERBOSE", "0");
}
}
