#pragma once
#include "quality.hpp"
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace uft {
enum class Mode { nmt, llm, hybrid };
enum class NmtModel { nllb, marian_en_id };
struct Resources { unsigned cpu_threads = 8; int gpu_layers = 0; bool retain_model = true; std::string llm_quant = "Q4_K_M"; NmtModel nmt_model=NmtModel::nllb; bool auto_gpu=false; };
struct Request { std::string text, source, target, context; Mode mode = Mode::nmt; Resources resources; quality::Glossary glossary; };
struct Result {
    std::string text, error;
    std::vector<std::string> warnings;
    bool cancelled = false;
    std::string primary_engine, alternative, alternative_engine;
    // Set only for a successful automatic-source request.
    std::string resolved_source;
};
struct Capabilities { std::vector<std::string> languages; bool context = false, auto_detect = false, gpu = false, post_edit = false; };
using Progress = std::function<void(double)>;
class Engine {
public:
    virtual ~Engine() = default;
    virtual Capabilities capabilities() const = 0;
    virtual void load(const std::filesystem::path&, const Resources&, std::stop_token, const Progress&) = 0;
    virtual void unload() noexcept = 0;
    virtual Result translate(const Request&, std::stop_token, const Progress&) = 0;
};
class Controller {
    Engine* nmt_; Engine* llm_;
public:
    explicit Controller(Engine* nmt = nullptr, Engine* llm = nullptr) : nmt_(nmt), llm_(llm) {}
    Result translate(const Request&, std::stop_token = {}, const Progress& = {}) const;
    // Call only from the serialized worker (or when no worker owns the engines).
    void release_models() const noexcept;
};
// One job at a time. The controller and engines must outlive the worker.
// Completion runs on the worker thread; UI callers must marshal to their event loop.
class Worker {
public:
    using Completion = std::function<void(Result)>;
    explicit Worker(const Controller&);
    ~Worker();
    bool submit(Request, Completion);
    // An operation must check cancellation before its commit point and return
    // its real outcome thereafter. Worker never masks a committed result.
    using Operation = std::function<Result(std::stop_token)>;
    bool submit_operation(Operation, Completion);
    void cancel();
private:
    struct Job { Operation operation; Completion complete; std::stop_token stop; };
    const Controller& controller_;
    std::mutex mutex_;
    std::condition_variable_any cv_;
    std::optional<Job> pending_;
    std::stop_source cancellation_;
    bool busy_ = false;
    std::jthread thread_;
    void run(std::stop_token);
};
class Storage {
    std::filesystem::path root_;
public:
    explicit Storage(const std::filesystem::path& home);
    const std::filesystem::path& root() const noexcept { return root_; }
    void redirect_caches() const;
};
}
