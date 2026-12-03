#include "llm.hpp"
#include "llm_registry.hpp"
#include "segmentation.hpp"
#include "asset_reader.hpp"
#include "token_piece.hpp"
#include "prompt_guard.hpp"
#include "quality.hpp"
#include <limits>
#include <llama.h>
#include <ggml-backend.h>
#include <glib.h>
#include <algorithm>
#include <array>
#include <cctype>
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
    std::unique_ptr<GChecksum, decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256), g_checksum_free);
    if (!hash) throw std::runtime_error("Cannot initialize model verification.");
    asset_reader::read_exact(path,asset.size,[&]{check(stop);},[&](std::string_view bytes){
        g_checksum_update(hash.get(),reinterpret_cast<const guchar*>(bytes.data()),static_cast<gssize>(bytes.size()));
    });
    if (asset.sha256 != g_checksum_get_string(hash.get()))
        throw std::runtime_error("GGUF checksum mismatch; only the registered translation model is accepted.");
}
std::size_t token_count(const llama_vocab* vocab,std::string_view text,bool special){
    if(text.size()>static_cast<std::size_t>(std::numeric_limits<int32_t>::max()))
        throw std::runtime_error("Tokenization input too large.");
    const auto n=llama_tokenize(vocab,text.data(),static_cast<int32_t>(text.size()),nullptr,0,false,special);
    if(n>=0||n==std::numeric_limits<int32_t>::min())throw std::runtime_error("Invalid tokenization size.");
    return static_cast<std::size_t>(-n);
}
std::vector<llama_token> tokenize(const llama_vocab* vocab, std::string_view text, bool special) {
    const auto count=token_count(vocab,text,special);
    if(count>32768)throw std::runtime_error("Tokenization output too large.");
    std::vector<llama_token> tokens(count);
    const int actual = llama_tokenize(vocab, text.data(), static_cast<int32_t>(text.size()), tokens.data(), static_cast<int32_t>(tokens.size()), false, special);
    if (actual != static_cast<int>(tokens.size())) throw std::runtime_error("Tokenization failed.");
    return tokens;
}
llama_token marker(const llama_vocab* vocab, std::string_view text) {
    auto ids = tokenize(vocab, text, true);
    if (ids.size() != 1) throw std::runtime_error("Unexpected HY-MT control token mapping.");
    return ids.front();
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
    if (r.text.empty() || r.text.size() > 128 * 1024 ||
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
        constexpr std::size_t context_limit=4096, max_output=1536, output_limit=2*1024*1024;
        constexpr auto prompt_limit=context_limit-max_output;
        if(llama_model_n_ctx_train(model)<static_cast<int>(context_limit))
            return failed("HY-MT model context is smaller than the registered budget.");
        const auto bos=marker(vocab,hymt::bos),user=marker(vocab,hymt::user),assistant=marker(vocab,hymt::assistant);
        const std::array markers{bos,user,assistant};
        const auto vocab_size=llama_vocab_n_tokens(vocab);
        if(!prompt_guard::valid_markers(markers,vocab_size))
            return failed("HY-MT control markers are invalid or not distinct.");
        auto count=[&](std::string_view text){
            check(stop);
            return token_count(vocab,hymt::prompt(r.source,r.target,text),false)+3;
        };
        const auto whole_count=count(r.text);
        const bool segmented=whole_count>prompt_limit;
        // Fit the whole request if possible: preserve the old prompt, sampling
        // and contextual behavior for normal inputs. Only oversized documents
        // are split, and all spans are planned before any inference.
        std::vector<segmentation::DocumentPart> parts;
        if(segmented)parts=segmentation::plan_document(r.text,prompt_limit,count);
        else parts.push_back({r.text,true});
        auto generate=[&](std::string_view text,const Progress& segment_progress)->Result{
            check(stop);
            const auto body=hymt::prompt(r.source,r.target,text);
            const auto total=segmented?token_count(vocab,body,false)+3:whole_count;
            if(total>prompt_limit||total<=3)return failed("HY-MT segment exceeds the exact prompt budget.");
            // One allocation for all prompt tokens. For a normal request,
            // reuse the exact size computed above instead of tokenizing again
            // to discover the required capacity.
            std::vector<llama_token> prompt(total);
            prompt[0]=bos;prompt[1]=user;prompt.back()=assistant;
            const auto actual=llama_tokenize(vocab,body.data(),static_cast<int32_t>(body.size()),
                prompt.data()+2,static_cast<int32_t>(total-3),false,false);
            if(actual!=static_cast<int32_t>(total-3))return failed("HY-MT prompt tokenization failed.");
            if(!prompt_guard::valid_plain(std::span<const llama_token>(prompt.data()+2,total-3),markers,vocab_size,
                [&](llama_token id){return llama_vocab_is_control(vocab,id)||llama_vocab_is_eog(vocab,id);}))
                return failed("Unexpected control token in plain HY-MT prompt data.");
            auto cp = llama_context_default_params();
            cp.n_ctx = context_limit;
            cp.n_batch = 256; cp.n_ubatch = 128; cp.n_seq_max = 1;
            cp.n_threads = cp.n_threads_batch = static_cast<int32_t>(std::clamp(r.resources.cpu_threads, 1u, 16u));
            cp.no_perf = true;
            cp.offload_kqv = r.resources.gpu_layers > 0;
            cp.op_offload = r.resources.gpu_layers > 0;
            cp.abort_callback = [](void* p){return static_cast<const std::stop_token*>(p)->stop_requested();};
            cp.abort_callback_data = &stop;
            // Fresh context and sampler per segment; no prior segment KV state or history.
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
                if (token==bos||token==user||token==assistant)
                    return failed("Unexpected generated HY-MT template marker.");
                if (llama_vocab_is_eog(vocab, token)) {
                    if (!quality::has_text(output))
                        return failed("HY-MT returned empty or invalid text.");
                    Result result; result.text=std::move(output);
                    return result;
                }
                if (llama_vocab_is_control(vocab, token)) return failed("Unexpected generated control token.");
                if(!token_piece::append(output,output_limit,[&](char* buffer,int32_t capacity){
                    return llama_token_to_piece(vocab,token,buffer,capacity,0,false);
                }))return failed("HY-MT segment exceeds bounded output size.");
                if (llama_decode(ctx.get(), llama_batch_get_one(&token, 1)) != 0) {
                    check(stop); return failed("HY-MT generation failed.");
                }
                if (segment_progress) segment_progress(static_cast<double>(n+1) / max_output);
            }
            return failed("HY-MT output limit reached without end-of-generation; no partial result returned.");
        };
        std::string output;
        output.reserve(r.text.size());
        bool previous_translated=false;
        std::size_t consumed=0;
        auto append=[&](std::string_view text){
            if(text.size()>output_limit-output.size())throw std::runtime_error("HY-MT document exceeds bounded output size.");
            output.append(text);
        };
        for(const auto& part:parts){
            check(stop);
            if(!part.translate)append(part.text);
            else{
                // Adjacent CJK sentence boundaries have no source spaces.
                if(previous_translated&&r.target!="ja"&&r.target!="zh-Hans")append(" ");
                auto result=generate(part.text,[&](double f){
                    if(progress)progress((static_cast<double>(consumed)+f*part.text.size())/r.text.size());
                });
                if(result.cancelled||!result.error.empty())return result;
                append(result.text);
            }
            previous_translated=part.translate;
            consumed+=part.text.size();
            if(progress)progress(static_cast<double>(consumed)/r.text.size());
        }
        check(stop);
        Result result;result.text=std::move(output);
        result.warnings.emplace_back("Experimental LLM translation; review meaning and formatting.");
        if(segmented)result.warnings.emplace_back("Long document translated in independent bounded segments; cross-segment context may be lost. Review the result.");
        return result;
    } catch (const Cancelled&) { return cancelled(); }
      catch (const std::exception& e) { return stop.stop_requested() ? cancelled() : failed(e.what()); }
}
}
