#include "llm.hpp"
#include "llm_registry.hpp"
#include "segmentation.hpp"
#include "asset_reader.hpp"
#include "token_piece.hpp"
#include "prompt_guard.hpp"
#include "quality.hpp"
#include "offload_policy.hpp"
#include <atomic>
#include <fstream>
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
// No log text is retained or emitted. Only a fixed error category is
// collected while a synchronous model load is in progress.
std::atomic<bool> classify_load_errors{false};
std::atomic<offload::LoadFailure> load_failure{offload::LoadFailure::unknown};
struct ErrorScope {
    ErrorScope(){
        load_failure.store(offload::LoadFailure::unknown);
        classify_load_errors.store(true);
    }
    ~ErrorScope(){classify_load_errors.store(false);}
};
struct Backend {
    Backend() {
        llama_log_set([](ggml_log_level level, const char* message, void*) {
            if(level!=GGML_LOG_LEVEL_ERROR||!message||!classify_load_errors.load())return;
            const auto category=offload::classify(message);
            auto expected=offload::LoadFailure::unknown;
            if(category!=expected)load_failure.compare_exchange_strong(expected,category);
        }, nullptr);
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
std::uint64_t available_memory(){
    // Linux MemAvailable includes reclaimable file cache, unlike MemFree.
    std::ifstream input("/proc/meminfo");
    std::string line;
    while(std::getline(input,line)){
        if(!line.starts_with("MemAvailable:"))continue;
        const auto pos=line.find_first_of("0123456789");
        if(pos==std::string::npos)return 0;
        try{
            const auto kb=std::stoull(line.substr(pos));
            if(kb>std::numeric_limits<std::uint64_t>::max()/1024)return 0;
            return kb*1024;
        }catch(...){return 0;}
    }
    return 0;
}
ggml_backend_dev_t target_gpu(){
    // Device order can change if an eGPU is attached. Select only the
    // recognized integrated AMD target; never a discrete/software GPU.
    for(std::size_t i=0;i<ggml_backend_dev_count();++i){
        auto dev=ggml_backend_dev_get(i);
        if(!dev)continue;
        const char* name=ggml_backend_dev_name(dev);
        const char* description=ggml_backend_dev_description(dev);
        if(!name||!description)continue;
        std::string desc=description;
        std::transform(desc.begin(),desc.end(),desc.begin(),[](unsigned char ch){return static_cast<char>(std::tolower(ch));});
        if(offload::target_device(name,desc,ggml_backend_dev_type(dev)==GGML_BACKEND_DEVICE_TYPE_IGPU))return dev;
    }
    return nullptr;
}
}
struct HyMtEngine::Impl {
    ModelPtr model{nullptr, llama_model_free};
    std::string quant;
    int layers = 0;
    int requested_layers=0;
    bool automatic=false;
    bool fallback=false;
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
    if(resources.gpu_layers<0||resources.gpu_layers>offload::max_layers)
        throw std::runtime_error("Explicit GPU offload must be between 0 and 16 layers.");
    if(impl_&&impl_->quant==asset->quant&&impl_->automatic==resources.auto_gpu&&
       (resources.auto_gpu||impl_->requested_layers==resources.gpu_layers))return;
    unload();
    check(stop);
    verify(path,*asset,stop);
    // A known dangerously low available-memory reading should not trigger
    // allocation of another model merely because GPU offload is disabled.
    const auto host_available=available_memory();
    if(host_available&&host_available<asset->size+768*offload::mib)
        throw std::runtime_error("Insufficient available system memory for this HY-MT quantization and context. Close other apps or choose a smaller installed quantization.");
    static Backend backend;
    (void)backend;
    if(!ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU))
        throw std::runtime_error("CPU inference backend is unavailable in this build.");
    int layers=resources.gpu_layers;
    ggml_backend_dev_t gpu=nullptr;
    bool fallback=resources.auto_gpu&&auto_gpu_failed_;
    if(resources.auto_gpu){
        layers=0;
        if(!auto_gpu_failed_){
            gpu=target_gpu();
            if(gpu){
                size_t free=0,total=0;
                ggml_backend_dev_memory(gpu,&free,&total);
                layers=offload::automatic_layers(asset->size,host_available,free,total);
            }
        }
    }else if(layers>0){
        gpu=target_gpu();
        if(!gpu)throw std::runtime_error("Recognized Radeon 680M Vulkan device unavailable.");
        size_t free=0,total=0;
        ggml_backend_dev_memory(gpu,&free,&total);
        if(free<asset->size+1024*offload::mib)
            throw std::runtime_error("Insufficient reported GPU memory for explicit offload.");
    }
    auto attempt=[&](int count){
        check(stop);
        auto params=llama_model_default_params();
        params.use_mmap=true;params.use_mlock=false;
        std::array<ggml_backend_dev_t,2> devices{};
        // CPU-only requires BOTH an empty list and main_gpu=-1 on the
        // pinned llama.cpp revision. One known iGPU uses list index zero.
        offload::configure_single_device(params,devices,LLAMA_SPLIT_MODE_NONE,count,gpu);
        params.progress_callback=[](float,void* p){return !static_cast<const std::stop_token*>(p)->stop_requested();};
        params.progress_callback_user_data=&stop;
        ErrorScope scope;
        ModelPtr loaded(llama_model_load_from_file(path.c_str(),params),llama_model_free);
        check(stop);
        return loaded;
    };
    auto next=std::make_unique<Impl>();
    next->model=attempt(layers);
    if(!next->model&&resources.auto_gpu&&layers>0){
        // Retrying cannot recover a model-specific incompatibility. Do
        // not repeat a known architecture/tokenizer/tensor/file failure.
        const auto cause=load_failure.load();
        if(cause!=offload::LoadFailure::architecture&&cause!=offload::LoadFailure::vocabulary&&
           cause!=offload::LoadFailure::tensor&&cause!=offload::LoadFailure::file){
            check(stop);
            auto_gpu_failed_=true;fallback=true;layers=0;
            next->model=attempt(0);
        }
    }
    if(!next->model){
        const auto category=load_failure.load();
        std::string message=layers>0?"HY-MT Vulkan load failed. ":"HY-MT CPU load failed. ";
        if(fallback)message="HY-MT CPU fallback load failed. ";
        message+=offload::explanation(category);
        message+=" Model file passed SHA-256 verification.";
        throw std::runtime_error(message);
    }
    next->quant=asset->quant;
    next->layers=layers;
    next->automatic=resources.auto_gpu;
    next->requested_layers=resources.gpu_layers;
    next->fallback=fallback;
    impl_=std::move(next);
    if(progress)progress(0.0);
}
Result HyMtEngine::translate(const Request& r,std::stop_token stop,const Progress& progress){
    bool retry_cpu=false;
    auto result=translate_once(r,stop,progress,retry_cpu);
    if(!retry_cpu||!r.resources.auto_gpu||stop.stop_requested()||result.cancelled)return result;
    // Discard the entire failed candidate, including earlier document parts.
    // One retry only, same model/quant/prompt, no retained partial output.
    unload();
    auto_gpu_failed_=true;
    retry_cpu=false;
    auto recovered=translate_once(r,stop,progress,retry_cpu);
    if(!recovered.cancelled&&!recovered.error.empty())recovered.error="Vulkan failed; CPU retry: "+recovered.error;
    return recovered;
}
Result HyMtEngine::translate_once(const Request& r, std::stop_token stop, const Progress& progress,bool& retry_cpu) {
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
        const auto actual_layers=impl_->layers;
        const bool fallback=impl_->fallback;
        auto backend_failed=[&](const char* reason){
            retry_cpu=r.resources.auto_gpu&&actual_layers>0&&!stop.stop_requested();
            return failed(reason);
        };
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
            cp.offload_kqv = actual_layers > 0;
            cp.op_offload = actual_layers > 0;
            cp.abort_callback = [](void* p){return static_cast<const std::stop_token*>(p)->stop_requested();};
            cp.abort_callback_data = &stop;
            // Fresh context and sampler per segment; no prior segment KV state or history.
            ContextPtr ctx(llama_init_from_model(model, cp), llama_free);
            if (!ctx) return backend_failed("Cannot allocate HY-MT context.");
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
                    check(stop); return backend_failed("HY-MT prompt decoding failed.");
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
                    check(stop); return backend_failed("HY-MT generation failed.");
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
        result.warnings.emplace_back(actual_layers>0?"LLM backend: Radeon 680M Vulkan, "+std::to_string(actual_layers)+" offloaded layers.":fallback?"LLM backend: CPU fallback (Vulkan failed this session).":r.resources.auto_gpu?"LLM backend: CPU (automatic; no safe GPU budget detected).":"LLM backend: CPU.");
        result.warnings.emplace_back("Experimental LLM translation; review meaning and formatting.");
        if(segmented)result.warnings.emplace_back("Long document translated in independent bounded segments; cross-segment context may be lost. Review the result.");
        return result;
    } catch (const Cancelled&) { return cancelled(); }
      catch (const std::exception& e) { return stop.stop_requested() ? cancelled() : failed(e.what()); }
}
}
