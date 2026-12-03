#include "llm.hpp"
#include "llm_registry.hpp"
#include <llama.h>
#include <ggml-backend.h>
#include <glib.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace uft {
namespace {
namespace fs = std::filesystem;
using ModelPtr = std::unique_ptr<llama_model, decltype(&llama_model_free)>;
using ContextPtr = std::unique_ptr<llama_context, decltype(&llama_free)>;
using SamplerPtr = std::unique_ptr<llama_sampler, decltype(&llama_sampler_free)>;
struct Cancelled {};
void check(std::stop_token stop) { if (stop.stop_requested()) throw Cancelled{}; }
Result failed(std::string msg) { Result r; r.error = std::move(msg); return r; }
Result cancelled() { Result r; r.cancelled = true; return r; }
struct Backend {
    Backend() {
        llama_log_set([](ggml_log_level, const char*, void*) {}, nullptr);
        llama_backend_init();
    }
    ~Backend() { llama_backend_free(); }
};
void verify(const fs::path& path, const hymt::Model& asset, std::stop_token stop) {
    if (!fs::is_regular_file(fs::symlink_status(path))) throw std::runtime_error("Install the selected official HY-MT GGUF in Models/LLM; see README.");
    if (fs::file_size(path) > 3ULL * 1024 * 1024 * 1024) throw std::runtime_error("Invalid registered GGUF size.");
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open GGUF.");
    std::unique_ptr<GChecksum, decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256), g_checksum_free);
    if (!hash) throw std::runtime_error("Cannot initialize model verification.");
    std::array<char, 128 * 1024> buffer{};
    while (in.read(buffer.data(), buffer.size()) || in.gcount() > 0) {
        check(stop);
        g_checksum_update(hash.get(), reinterpret_cast<const guchar*>(buffer.data()), in.gcount());
    }
    if (in.bad() || !in.eof() || asset.sha256 != g_checksum_get_string(hash.get()))
        throw std::runtime_error("GGUF checksum mismatch; only the registered translation model is accepted.");
}
std::vector<llama_token> tokenize(const llama_vocab* vocab, std::string_view text, bool special) {
    const int count = llama_tokenize(vocab, text.data(), static_cast<int32_t>(text.size()), nullptr, 0, false, special);
    if (count >= 0 || count < -32768) throw std::runtime_error("Invalid tokenization size.");
    std::vector<llama_token> tokens(static_cast<size_t>(-count));
    const int actual = llama_tokenize(vocab, text.data(), static_cast<int32_t>(text.size()), tokens.data(), static_cast<int32_t>(tokens.size()), false, special);
    if (actual != static_cast<int>(tokens.size())) throw std::runtime_error("Tokenization failed.");
    return tokens;
}
llama_token marker(const llama_vocab* vocab, std::string_view text) {
    auto ids = tokenize(vocab, text, true);
    if (ids.size() != 1) throw std::runtime_error("Unexpected HY-MT control token mapping.");
    return ids.front();
}
std::string piece(const llama_vocab* vocab, llama_token token) {
    std::array<char, 128> small{};
    int n = llama_token_to_piece(vocab, token, small.data(), small.size(), 0, false);
    if (n >= 0) return {small.data(), static_cast<size_t>(n)};
    if (n < -65536) throw std::runtime_error("Invalid token piece size.");
    std::string big(static_cast<size_t>(-n), '\0');
    n = llama_token_to_piece(vocab, token, big.data(), static_cast<int32_t>(big.size()), 0, false);
    if (n < 0 || static_cast<size_t>(n) > big.size()) throw std::runtime_error("Token decoding failed.");
    big.resize(n);
    return big;
}
ggml_backend_dev_t target_gpu() {
    // Never choose the external GPU or a software Vulkan device automatically.
    auto dev = ggml_backend_dev_by_name("Vulkan0");
    if (!dev) throw std::runtime_error("Vulkan0 is unavailable; use CPU (0 GPU layers).");
    const char* description = ggml_backend_dev_description(dev);
    if (!description) throw std::runtime_error("Cannot identify Vulkan0; use CPU.");
    std::string desc = description;
    std::transform(desc.begin(), desc.end(), desc.begin(), [](unsigned char ch){ return static_cast<char>(std::tolower(ch)); });
    if (desc.find("680m") == std::string::npos && desc.find("rembrandt") == std::string::npos)
        throw std::runtime_error("Vulkan0 is not recognized as Radeon 680M/Rembrandt; use CPU.");
    return dev;
}
}
struct HyMtEngine::Impl {
    ModelPtr model{nullptr, llama_model_free};
    std::string quant;
    int layers = 0;
};
HyMtEngine::HyMtEngine(fs::path directory) : dir_(std::move(directory)) {}
HyMtEngine::~HyMtEngine() = default;
Capabilities HyMtEngine::capabilities() const {
    Capabilities caps;
    caps.gpu = true; // Compile-time capability, not proof of an available device.
    for (const auto& language : hymt::languages) caps.languages.emplace_back(language.code);
    return caps;
}
void HyMtEngine::unload() noexcept { impl_.reset(); }
void HyMtEngine::load(const fs::path& path, const Resources& resources, std::stop_token stop, const Progress& progress) {
    const auto* asset = hymt::model(resources.llm_quant);
    if (!asset || path != dir_ / asset->filename) throw std::runtime_error("Unregistered HY-MT model.");
    if (resources.gpu_layers < 0 || resources.gpu_layers > 16) throw std::runtime_error("Preview GPU offload must be between 0 and 16 layers.");
    if (impl_ && impl_->quant == asset->quant && impl_->layers == resources.gpu_layers) return;
    unload();
    check(stop);
    verify(path, *asset, stop);
    static Backend backend;
    (void)backend;
    auto params = llama_model_default_params();
    params.n_gpu_layers = resources.gpu_layers;
    params.use_mmap = true;
    params.use_mlock = false;
    params.split_mode = LLAMA_SPLIT_MODE_NONE;
    std::array<ggml_backend_dev_t, 2> devices{};
    if (resources.gpu_layers > 0) {
        devices[0] = target_gpu();
        size_t free = 0, total = 0;
        ggml_backend_dev_memory(devices[0], &free, &total);
        // Conservative initial guard: reserve 1 GiB in addition to the entire
        // file size even when only some layers are offloaded. Not a guarantee.
        const auto reserve = 1024ULL * 1024 * 1024;
        if (free < fs::file_size(path) + reserve)
            throw std::runtime_error("Insufficient reported GPU memory headroom; use CPU or a smaller quant.");
    }
    params.devices = devices.data();
    params.progress_callback = [](float, void* p){ return !static_cast<const std::stop_token*>(p)->stop_requested(); };
    params.progress_callback_user_data = &stop;
    auto next = std::make_unique<Impl>();
    next->model.reset(llama_model_load_from_file(path.c_str(), params));
    check(stop);
    if (!next->model) throw std::runtime_error("HY-MT model could not be loaded.");
    next->quant = asset->quant;
    next->layers = resources.gpu_layers;
    impl_ = std::move(next);
    if (progress) progress(0.0);
}
Result HyMtEngine::translate(const Request& r, std::stop_token stop, const Progress& progress) {
    if (!hymt::language(r.source) || !hymt::language(r.target) || r.source == r.target)
        return failed("HY-MT requires two distinct supported explicit languages. Norwegian is available in NMT mode only.");
    if (!r.context.empty()) return failed("Contextual HY-MT translation is not yet validated.");
    if (r.text.empty() || r.text.size() > 32 * 1024 ||
        !g_utf8_validate(r.text.data(), static_cast<gssize>(r.text.size()), nullptr))
        return failed("Invalid or oversized UTF-8 input; use a smaller section.");
    const auto* asset = hymt::model(r.resources.llm_quant);
    if (!asset) return failed("Select a registered GGUF quantization.");
    struct Retention { HyMtEngine& self; bool retain; ~Retention(){if(!retain) self.unload();} } retention{*this, r.resources.retain_model};
    try {
        check(stop);
        load(dir_ / asset->filename, r.resources, stop, {});
        auto* model = impl_->model.get();
        const auto* vocab = llama_model_get_vocab(model);
        std::vector<llama_token> prompt{marker(vocab, hymt::bos), marker(vocab, hymt::user)};
        // Tokenize source data with special-token interpretation disabled.
        auto body = tokenize(vocab, hymt::prompt(r.source, r.target, r.text), false);
        prompt.insert(prompt.end(), body.begin(), body.end());
        prompt.push_back(marker(vocab, hymt::assistant));
        constexpr size_t context_limit = 4096;
        constexpr size_t max_output = 1536;
        if (prompt.size() > context_limit - max_output ||
            llama_model_n_ctx_train(model) < static_cast<int>(context_limit))
            return failed("Text exceeds the bounded HY-MT context; split it manually.");
        auto cp = llama_context_default_params();
        cp.n_ctx = context_limit;
        cp.n_batch = 256; cp.n_ubatch = 128; cp.n_seq_max = 1;
        cp.n_threads = cp.n_threads_batch = static_cast<int32_t>(std::clamp(r.resources.cpu_threads, 1u, 16u));
        cp.no_perf = true;
        cp.offload_kqv = r.resources.gpu_layers > 0;
        cp.op_offload = r.resources.gpu_layers > 0;
        cp.abort_callback = [](void* p){return static_cast<const std::stop_token*>(p)->stop_requested();};
        cp.abort_callback_data = &stop;
        // Release the context/KV state after every request; keep only weights if requested.
        ContextPtr ctx(llama_init_from_model(model, cp), llama_free);
        if (!ctx) return failed("Cannot allocate HY-MT context.");
        auto sp = llama_sampler_chain_default_params(); sp.no_perf = true;
        SamplerPtr sampler(llama_sampler_chain_init(sp), llama_sampler_free);
        if (!sampler) return failed("Cannot allocate sampler.");
        // Publisher's sampling settings, fixed seed for reproducible regression testing.
        llama_sampler_chain_add(sampler.get(), llama_sampler_init_penalties(64, 1.05f, 0.0f, 0.0f));
        llama_sampler_chain_add(sampler.get(), llama_sampler_init_top_k(20));
        llama_sampler_chain_add(sampler.get(), llama_sampler_init_top_p(0.6f, 1));
        llama_sampler_chain_add(sampler.get(), llama_sampler_init_temp(0.7f));
        llama_sampler_chain_add(sampler.get(), llama_sampler_init_dist(42));
        for (size_t pos = 0; pos < prompt.size();) {
            check(stop);
            const auto len = std::min<size_t>(256, prompt.size()-pos);
            if (llama_decode(ctx.get(), llama_batch_get_one(prompt.data()+pos, static_cast<int32_t>(len))) != 0) {
                check(stop); return failed("HY-MT prompt decoding failed.");
            }
            pos += len;
        }
        std::string output;
        for (size_t n = 0; n < max_output; ++n) {
            check(stop);
            auto token = llama_sampler_sample(sampler.get(), ctx.get(), -1);
            if (token < 0 || token >= llama_vocab_n_tokens(vocab)) return failed("Invalid generated token.");
            if (llama_vocab_is_eog(vocab, token)) {
                if (output.find_first_not_of(" \t\r\n") == std::string::npos ||
                    !g_utf8_validate(output.data(), static_cast<gssize>(output.size()), nullptr))
                    return failed("HY-MT returned empty or invalid text.");
                Result result; result.text = std::move(output);
                result.warnings.emplace_back("Experimental LLM translation; review meaning and formatting.");
                return result;
            }
            if (llama_vocab_is_control(vocab, token)) return failed("Unexpected generated control token.");
            output += piece(vocab, token);
            if (llama_decode(ctx.get(), llama_batch_get_one(&token, 1)) != 0) {
                check(stop); return failed("HY-MT generation failed.");
            }
            if (progress) progress(static_cast<double>(n+1) / max_output);
        }
        return failed("HY-MT output limit reached without end-of-generation; no partial result returned.");
    } catch (const Cancelled&) { return cancelled(); }
      catch (const std::exception& e) { return stop.stop_requested() ? cancelled() : failed(e.what()); }
}
}
