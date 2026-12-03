#include "core.hpp"
#include "quality.hpp"
#include "detection.hpp"
#include <algorithm>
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
bool supports(const Engine& engine,const Request& r) {
    const auto caps=engine.capabilities();
    const auto has=[&](const std::string& lang){
        return std::find(caps.languages.begin(),caps.languages.end(),lang)!=caps.languages.end();
    };
    return has(r.source)&&has(r.target);
}
bool usable(const Result& r) {
    return !r.cancelled && r.error.empty() && r.text.size()<=2*1024*1024 && quality::has_text(r.text);
}
Result run_candidate(Engine& engine,const Request& r,std::stop_token stop,const Progress& progress) {
    try { return engine.translate(r,stop,progress); }
    catch (...) { return stop.stop_requested()?cancelled():failure("Engine raised an error."); }
}
void append_checks(Result& r,const Request& request) {
    if(!usable(r))return;
    auto warnings=quality::compare(request.text,r.text,request.source,request.target).warnings();
    r.warnings.insert(r.warnings.end(),warnings.begin(),warnings.end());
    auto terms=quality::glossary_warnings(request.text,r.text,request.glossary);
    r.warnings.insert(r.warnings.end(),terms.begin(),terms.end());
}
Result hybrid(Engine& nmt,Engine& llm,const Request& request,std::stop_token stop,const Progress& progress) {
    if(!supports(nmt,request)||!supports(llm,request))
        return failure("Hybrid requires both engines to support the selected explicit languages. Use an individual engine for other pairs.");
    // Avoid simultaneous residency even when an engine fails or throws.
    struct Cleanup { Engine& a; Engine& b; ~Cleanup(){a.unload();b.unload();} } cleanup{nmt,llm};
    nmt.unload();llm.unload();
    auto r=request;
    r.resources.retain_model=false;
    r.mode=Mode::nmt;
    auto a=run_candidate(nmt,r,stop,[&](double f){if(progress)progress(0.5*std::clamp(f,0.0,1.0));});
    nmt.unload();
    if(stop.stop_requested()||a.cancelled)return cancelled();
    r.mode=Mode::llm;
    auto b=run_candidate(llm,r,stop,[&](double f){if(progress)progress(0.5+0.5*std::clamp(f,0.0,1.0));});
    llm.unload();
    if(stop.stop_requested()||b.cancelled)return cancelled();
    const bool av=usable(a),bv=usable(b);
    if(!av&&!bv)return failure("Both hybrid candidates failed. NMT: "+(a.error.empty()?"No output.":a.error)+" LLM: "+(b.error.empty()?"No output.":b.error));
    if(!av||!bv) {
        auto out=av?std::move(a):std::move(b);
        const auto& unavailable=av?b:a;
        out.primary_engine=av?"NMT":"LLM";
        out.warnings.emplace_back(std::string("Hybrid incomplete: ")+(av?"LLM":"NMT")+" failed: "+(unavailable.error.empty()?"No output.":unavailable.error));
        append_checks(out,request);
        return stop.stop_requested()?cancelled():std::move(out);
    }
    const auto qa=quality::compare(request.text,a.text,request.source,request.target),qb=quality::compare(request.text,b.text,request.source,request.target);
    // A placeholder improvement must not discard a term that the baseline preserved.
    const auto terms_a=quality::glossary_warnings(request.text,a.text,request.glossary);
    const auto terms_b=quality::glossary_warnings(request.text,b.text,request.glossary);
    const bool terminology_no_regression=std::all_of(terms_b.begin(),terms_b.end(),[&](const auto& w){
        return std::find(terms_a.begin(),terms_a.end(),w)!=terms_a.end();
    });
    // Only promote a placeholder-preserving candidate if no other detected
    // structural property regresses. This is not semantic ranking.
    const bool prefer_llm=!qa.placeholders && qb.placeholders &&
        (!qa.numbers||qb.numbers)&&(!qa.acronyms||qb.acronyms)&&
        (!qa.line_breaks||qb.line_breaks)&&qb.valid_unicode&&terminology_no_regression;
    auto& primary=prefer_llm?b:a;
    auto& alternative=prefer_llm?a:b;
    Result out=std::move(primary);
    out.primary_engine=prefer_llm?"LLM":"NMT";
    out.alternative_engine=prefer_llm?"NMT":"LLM";
    out.alternative=std::move(alternative.text);
    for(const auto& w:(prefer_llm?qb:qa).warnings())out.warnings.emplace_back(out.primary_engine+": "+w);
    for(const auto& w:alternative.warnings)out.warnings.emplace_back(out.alternative_engine+": "+w);
    for(const auto& w:(prefer_llm?qa:qb).warnings())out.warnings.emplace_back(out.alternative_engine+": "+w);
    for(const auto& w:(prefer_llm?terms_b:terms_a))out.warnings.emplace_back(out.primary_engine+": "+w);
    for(const auto& w:(prefer_llm?terms_a:terms_b))out.warnings.emplace_back(out.alternative_engine+": "+w);
    if(prefer_llm)out.warnings.emplace_back("LLM displayed because it preserved the detected literal placeholders; meaning is not verified.");
    else out.warnings.emplace_back("NMT baseline displayed; no calibrated semantic ranking is available.");
    if(out.text==out.alternative)out.warnings.emplace_back("Candidates match exactly; agreement is not proof of accuracy.");
    else out.warnings.emplace_back("Candidates differ; compare both before relying on the translation.");
    return stop.stop_requested()?cancelled():std::move(out);
}
}
Result Controller::translate(const Request& r, std::stop_token stop, const Progress& progress) const {
    if (stop.stop_requested()) return cancelled();
    if (r.text.size()>128*1024||!quality::valid_utf8(r.text))return failure("Source must be valid UTF-8 and at most 128 KiB.");
    if (!quality::has_text(r.text)) return failure("Enter source text.");
    if (r.source.empty() || r.target.empty() || r.target == "auto") return failure("Select a target language.");
    if (r.source == r.target) return failure("Source and target languages must differ.");
    if(r.mode!=Mode::nmt&&r.mode!=Mode::llm&&r.mode!=Mode::hybrid)return failure("Unknown translation mode.");
    try{quality::validate_glossary(r.glossary);}catch(const std::exception& e){return failure(e.what());}
    if(r.source=="auto"){
        if(!r.glossary.empty())return failure("Select the source language explicitly before using a language-pair glossary.");
        try {
            const auto detected=detect_language(r.text);
            if(stop.stop_requested())return cancelled();
            if(detected.language.empty())return failure(detected.error);
            if(detected.language==r.target)return failure("Automatically detected source matches the target. Select another target or confirm the source explicitly.");
            // The same explicit detected source reaches both hybrid candidates.
            auto resolved=r;
            resolved.source=detected.language;
            auto result=translate(resolved,stop,progress);
            if(!result.cancelled&&result.error.empty()){
                result.resolved_source=detected.language;
                result.warnings.insert(result.warnings.begin(),"Automatically detected source: "+detected.language+". Verify the language if the translation appears incorrect.");
            }
            return stop.stop_requested()?cancelled():std::move(result);
        }catch(const std::exception&){return stop.stop_requested()?cancelled():failure("Language detection failed. Select the source explicitly.");}
    }
    if(r.mode!=Mode::llm){
        if(r.resources.nmt_model!=NmtModel::nllb&&r.resources.nmt_model!=NmtModel::marian_en_id)return failure("Unknown NMT model.");
        if(r.resources.nmt_model==NmtModel::marian_en_id&&(r.source!="en"||r.target!="id"))
            return failure("Selected OPUS-MT model supports English to Indonesian only. Choose NLLB for other pairs.");
    }
    if (r.mode == Mode::hybrid) {
        if(!nmt_||!llm_)return failure("Hybrid requires both translation engines.");
        try { return hybrid(*nmt_,*llm_,r,stop,progress); }
        catch (...) { return stop.stop_requested()?cancelled():failure("Hybrid translation failed."); }
    }
    auto* engine = r.mode == Mode::nmt ? nmt_ : llm_;
    if (!engine) return failure("This translation engine is not available in the foundation build.");
    try {
        // This integrated GPU shares memory with the CPU. Keep at most one engine resident.
        if (r.mode == Mode::nmt && llm_) llm_->unload();
        if (r.mode == Mode::llm && nmt_) nmt_->unload();
        auto result = engine->translate(r, stop, progress);
        if(stop.stop_requested())return cancelled();
        if(result.cancelled)return cancelled();
        if(!result.error.empty())return failure(std::move(result.error));
        if(!usable(result))return failure("Translation engine returned empty, oversized or invalid UTF-8 output.");
        result.primary_engine=r.mode==Mode::nmt?"NMT":"LLM";
        append_checks(result,r);
        return stop.stop_requested()?cancelled():std::move(result);
    } catch (...) { return stop.stop_requested() ? cancelled() : failure("Translation engine failed."); }
}
void Controller::release_models() const noexcept {
    if(nmt_)nmt_->unload();
    if(llm_ && llm_!=nmt_)llm_->unload();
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
        try { result = job.stop.stop_requested() ? cancelled() : job.operation(job.stop); }
        catch (...) { result = failure("Operation failed."); }
        lock.lock();
        // Operations own their cancellation/commit boundary. Do not replace
        // successful committed installs, removals or releases with cancellation.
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
