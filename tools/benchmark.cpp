#include "core.hpp"
#include "instance_lock.hpp"
#include <glib.h>
#include "evaluation.hpp"
#include "bleu.hpp"
#include "evaluation_input.hpp"
#include "model_catalog.hpp"
#include "quality.hpp"
#ifdef UFT_HAVE_NMT
#include "nmt.hpp"
#endif
#ifdef UFT_HAVE_LLM
#include "llm.hpp"
#endif
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
namespace {
using namespace uft;
using evaluation::Chrf;
namespace fs=std::filesystem;
int integer(std::string_view s,int lo,int hi){
    int v=0;const auto [p,e]=std::from_chars(s.data(),s.data()+s.size(),v);
    if(e!=std::errc{}||p!=s.data()+s.size()||v<lo||v>hi)throw std::runtime_error("Invalid thread or GPU layer count.");
    return v;
}
bool supports(const Engine* engine,const Request& r){
    if(!engine)return false;
    const auto caps=engine->capabilities();
    return std::find(caps.languages.begin(),caps.languages.end(),r.source)!=caps.languages.end()&&
           std::find(caps.languages.begin(),caps.languages.end(),r.target)!=caps.languages.end();
}
int llm_lifecycle(Controller& controller,Request r){
    // Fixed public synthetic input. No caller text, model acquisition or
    // raw output. Run separately from throughput measurements.
    r.text="Good morning.";r.resources.retain_model=true;
    auto success=[](const Result& out){return out.error.empty()&&!out.cancelled&&quality::has_text(out.text)&&out.primary_engine=="LLM";};
    auto cancelled=[](const Result& out){return out.cancelled&&out.error.empty()&&out.text.empty()&&out.alternative.empty();};
    auto fail=[](const char* stage){std::cerr<<"llm_lifecycle_failed="<<stage<<'\n';return 1;};
    std::stop_source pre;pre.request_stop();
    if(!cancelled(controller.translate(r,pre.get_token())))return fail("pre_cancel");
    const auto first=controller.translate(r);
    if(!success(first)){
        const std::string_view error=first.error;
        // Report only fixed app-generated failure messages, never arbitrary
        // library text, private paths or source/candidate content.
        if(error.starts_with("HY-MT CPU load failed. ")||
           error.starts_with("HY-MT CPU fallback load failed. ")||
           error.starts_with("HY-MT Vulkan load failed. ")||
           error.starts_with("Insufficient available system memory for this HY-MT quantization"))
            std::cerr<<"llm_load_error="<<error<<'\n';
        return fail("initial_inference");
    }
    std::cout<<"llm_lifecycle_initial_inference=passed\n";
    for(const auto& w:first.warnings)if(w.starts_with("LLM backend: "))std::cout<<"llm_backend="<<w.substr(13)<<'\n';
    struct rusage before{},after{};
    if(::getrusage(RUSAGE_SELF,&before)!=0)return fail("idle_measurement");
    const auto start=std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    if(::getrusage(RUSAGE_SELF,&after)!=0)return fail("idle_measurement");
    const auto us=[](const timeval& t){return 1000000LL*t.tv_sec+t.tv_usec;};
    const auto cpu=us(after.ru_utime)+us(after.ru_stime)-us(before.ru_utime)-us(before.ru_stime);
    std::cout<<"llm_retained_idle_cpu_us="<<cpu<<"\nllm_retained_idle_wall_us="
             <<std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()<<'\n';
    std::stop_source mid;
    bool progress_seen=false;
    auto interrupted=controller.translate(r,mid.get_token(),[&](double fraction){
        if(fraction>0.0&&fraction<1.0){progress_seen=true;mid.request_stop();}
    });
    if(!progress_seen||!cancelled(interrupted))return fail("generation_cancel");
    std::cout<<"llm_lifecycle_generation_cancel=passed\n";
    if(!success(controller.translate(r)))return fail("post_cancel_recovery");
    controller.release_models();
    r.resources.retain_model=false;
    if(!success(controller.translate(r)))return fail("reload_after_release");
    controller.release_models();
    std::cout<<"llm_lifecycle_post_cancel_and_reload=passed\nllm_lifecycle=passed\n";
    return 0;
}
struct Scores {
    Chrf chrf;
    std::optional<evaluation::Bleu> bleu;
    explicit Scores(bool enabled){if(enabled)bleu.emplace();}
    void add(std::string_view h,std::string_view r){chrf.add(h,r);if(bleu)bleu->add(h,r);}
};
void print_score(const char* name,const Scores& metrics,std::size_t total){
    const auto& score=metrics.chrf;
    std::cout<<name<<"_rows="<<score.segments()<<'/'<<total<<'\n';
    if(score.segments()==total)std::cout<<name<<"_chrf2="<<score.score()<<'\n';
    else if(score.segments())std::cout<<name<<"_partial_chrf2_not_comparable="<<score.score()<<'\n';
    else std::cout<<name<<"_chrf2=NA\n";
    if(metrics.bleu){
        if(score.segments()==total)std::cout<<name<<"_bleu_13a="<<metrics.bleu->score()<<'\n';
        else if(score.segments())std::cout<<name<<"_partial_bleu_13a_not_comparable="<<metrics.bleu->score()<<'\n';
        else std::cout<<name<<"_bleu_13a=NA\n";
    }else std::cout<<name<<"_bleu_13a=NA_unsupported_target_tokenization\n";
}
}
int main(int argc,char** argv){
    ::umask(0077);
    try{
        if((argc<10||argc>12)||std::string_view(argv[1])!="--accept-model-terms"){
            std::cerr<<"Usage: uft_benchmark --accept-model-terms nmt|llm|hybrid SOURCE TARGET SOURCE.txt REF.txt THREADS QUANT GPU_LAYERS|auto [nllb|marian-en-id] [--fingerprint|--roundtrip|--row-flags|--llm-lifecycle]\n";
            return 2;
        }
        Request r;
        const std::string_view mode=argv[2];
        if(mode=="nmt")r.mode=Mode::nmt;else if(mode=="llm")r.mode=Mode::llm;else if(mode=="hybrid")r.mode=Mode::hybrid;else throw std::runtime_error("Unknown evaluation mode.");
        r.source=argv[3];r.target=argv[4];r.resources.cpu_threads=integer(argv[7],1,16);
        r.resources.llm_quant=argv[8];
        r.resources.auto_gpu=std::string_view(argv[9])=="auto";
        r.resources.gpu_layers=r.resources.auto_gpu?0:integer(argv[9],0,16);
        const std::string_view nmt_model=argc>=11?argv[10]:"nllb";
        const bool fingerprint=argc==12&&std::string_view(argv[11])=="--fingerprint";
        const bool roundtrip=argc==12&&std::string_view(argv[11])=="--roundtrip";
        const bool row_flags=argc==12&&std::string_view(argv[11])=="--row-flags";
        const bool lifecycle=argc==12&&std::string_view(argv[11])=="--llm-lifecycle";
        if(argc==12&&!fingerprint&&!roundtrip&&!row_flags&&!lifecycle)throw std::runtime_error("Unknown benchmark option.");
        if(lifecycle&&(r.mode!=Mode::llm||r.source!="en"||r.target!="id"||nmt_model!="nllb"))
            throw std::runtime_error("LLM lifecycle requires LLM-only en to id with nllb selector.");
        if(fingerprint&&r.mode!=Mode::nmt)throw std::runtime_error("Fingerprint diagnostic supports NMT only.");
        if(nmt_model=="marian-en-id"){
            if(r.mode==Mode::llm||r.source!="en"||r.target!="id")throw std::runtime_error("Marian benchmark requires NMT or hybrid English to Indonesian.");
            r.resources.nmt_model=NmtModel::marian_en_id;
        }else if(nmt_model!="nllb")throw std::runtime_error("Unknown NMT model.");
        if(r.source==r.target||!hymt::model(r.resources.llm_quant))throw std::runtime_error("Invalid language pair or quantization.");
        if(r.mode==Mode::nmt&&(r.resources.gpu_layers!=0||r.resources.auto_gpu))throw std::runtime_error("NMT is CPU-only.");
        auto source=evaluation_input::lines(argv[5]),refs=evaluation_input::lines(argv[6]);
        if(source.size()!=refs.size())throw std::runtime_error("Source and reference row counts differ.");
        if(row_flags&&source.size()>64)throw std::runtime_error("Row diagnostic supports at most 64 synthetic rows.");
        if(roundtrip&&(r.mode!=Mode::nmt||nmt_model!="nllb"||source.size()>64))
            throw std::runtime_error("Round-trip diagnostic requires NLLB NMT, at most 64 aligned rows.");
        if(roundtrip&&std::any_of(source.begin(),source.end(),[](const auto& line){return line.size()>4096;}))
            throw std::runtime_error("Round-trip diagnostic limits source rows to 4096 bytes.");
        // Validate all rows before any model loading.
        for(std::size_t i=0;i<source.size();++i){Chrf check;check.add("",source[i]);check.add("",refs[i]);}
        const char* home=std::getenv("HOME");if(!home)throw std::runtime_error("HOME is required.");
        Storage storage(home);storage.redirect_caches();InstanceLock lock(storage.root()/"State/instance.lock");
        if(lock.status()!=LockStatus::acquired)throw std::runtime_error("Application storage is locked or unsafe; close the GUI first.");
        std::unique_ptr<Engine> nmt,llm;
#ifdef UFT_HAVE_NMT
        nmt=std::make_unique<NllbEngine>(catalog::installed(storage.root(),0),catalog::installed(storage.root(),catalog::marian_index));
#endif
#ifdef UFT_HAVE_LLM
        llm=std::make_unique<HyMtEngine>(storage.root()/"Models/LLM");
#endif
        if((r.mode!=Mode::llm&&!supports(nmt.get(),r))||(r.mode!=Mode::nmt&&!supports(llm.get(),r)))
            throw std::runtime_error("Selected engine(s) do not support this language pair.");
        Controller controller(nmt.get(),llm.get());
        if(lifecycle)return llm_lifecycle(controller,r);
        const bool bleu_target=evaluation::bleu_13a_language(r.target);
        Scores primary(bleu_target),nmt_paired(bleu_target),llm_paired(bleu_target),
            roundtrip_metric(evaluation::bleu_13a_language(r.source));
        std::cout<<"metric_bleu=uft-bleu-v1|tok:13a|case:mixed|smooth:exp|eff:no|refs:1\n";
        std::size_t reverse_failed=0,reverse_exact=0;
        double reverse_ms=0;
        // Optional corpus fingerprint, intended only for non-sensitive
        // synthetic fixtures. Frame each row by status and byte length.
        std::unique_ptr<GChecksum,decltype(&g_checksum_free)> digest(
            fingerprint?g_checksum_new(G_CHECKSUM_SHA256):nullptr,g_checksum_free);
        if(fingerprint&&!digest)throw std::runtime_error("Cannot initialize output fingerprint.");
        auto update=[&](std::string_view value){
            if(digest)g_checksum_update(digest.get(),reinterpret_cast<const guchar*>(value.data()),static_cast<gssize>(value.size()));
        };
        update("uft-nmt-output-v1\n");
        std::vector<double> latency;
        std::size_t failed=0,flagged=0,incomplete=0,nmt_selected=0,llm_selected=0;
        std::size_t number_flags=0,acronym_flags=0,placeholder_flags=0,line_flags=0;
        for(std::size_t i=0;i<source.size();++i){
            r.text=source[i];
            const auto start=std::chrono::steady_clock::now();
            auto out=controller.translate(r);
            latency.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
            if(out.cancelled||!out.error.empty()||out.text.size()>128*1024||!quality::has_text(out.text)){
                if(row_flags)std::cout<<"row="<<i+1<<" status=failed\n";
                update("F\n");++failed;continue;
            }
            if(digest){update("S"+std::to_string(out.text.size())+":");update(out.text);}
            primary.add(out.text,refs[i]);
            const auto structural=quality::compare(r.text,out.text,r.source,r.target);
            if(!structural.numbers)++number_flags;
            if(!structural.acronyms)++acronym_flags;
            if(!structural.placeholders)++placeholder_flags;
            if(!structural.line_breaks)++line_flags;
            if(!structural.numbers||!structural.acronyms||!structural.placeholders||!structural.line_breaks){
                ++flagged;
                if(row_flags)std::cout<<"row="<<i+1<<" numeric="<<!structural.numbers
                    <<" acronym="<<!structural.acronyms<<" placeholder="<<!structural.placeholders
                    <<" line_break="<<!structural.line_breaks<<'\n';
            }
            if(out.primary_engine=="NMT")++nmt_selected;
            if(out.primary_engine=="LLM")++llm_selected;
            if(roundtrip){
                Request reverse=r;
                std::swap(reverse.source,reverse.target);
                reverse.text=out.text;
                if(reverse.text.size()>128*1024){++reverse_failed;continue;}
                const auto begin=std::chrono::steady_clock::now();
                const auto restored=controller.translate(reverse);
                reverse_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
                if(restored.cancelled||!restored.error.empty()||restored.text.size()>128*1024||
                   !quality::has_text(restored.text)){++reverse_failed;continue;}
                roundtrip_metric.add(restored.text,source[i]);
                if(restored.text==source[i])++reverse_exact;
            }
            if(r.mode==Mode::hybrid){
                if(out.alternative.size()>128*1024||!quality::has_text(out.alternative)){++incomplete;continue;}
                nmt_paired.add(out.primary_engine=="NMT"?out.text:out.alternative,refs[i]);
                llm_paired.add(out.primary_engine=="LLM"?out.text:out.alternative,refs[i]);
            }
        }
        if(nmt)nmt->unload();
        if(llm)llm->unload();
        const auto first=latency.front();
        auto warm=latency;
        warm.erase(warm.begin());
        std::sort(warm.begin(),warm.end());
        std::sort(latency.begin(),latency.end());
        double total_ms=0;for(auto ms:latency)total_ms+=ms;
        const auto mid=latency.size()/2;
        const double median=latency.size()%2?latency[mid]:(latency[mid-1]+latency[mid])*0.5;
        struct rusage usage{};
        std::cout<<std::fixed<<std::setprecision(3)
                 <<"metric=uft-chrf2-v1|char:6|beta:2|case:mixed|space:no|effective:yes|refs:1\n"
                 <<"mode="<<mode<<"\nnmt_model="<<nmt_model<<"\nsource="<<r.source<<"\ntarget="<<r.target
                 <<"\nthreads="<<r.resources.cpu_threads<<"\nquant="<<r.resources.llm_quant
                 <<"\ngpu_layers_requested="<<(r.resources.auto_gpu?std::string("auto"):std::to_string(r.resources.gpu_layers))<<"\nrows="<<source.size()
                 <<"\nfailed="<<failed<<"\nincomplete_hybrid="<<incomplete<<"\nstructural_flags="<<flagged
                 <<"\nnumber_flags="<<number_flags<<"\nacronym_flags="<<acronym_flags
                 <<"\nplaceholder_flags="<<placeholder_flags<<"\nline_break_flags="<<line_flags
                 <<"\nnmt_selected="<<nmt_selected<<"\nllm_selected="<<llm_selected
                 <<"\nfirst_request_ms="<<first<<"\nmedian_request_ms="<<median<<"\ntotal_request_ms="<<total_ms<<'\n';
        if(!warm.empty())std::cout<<"warm_median_request_ms="<<(warm.size()%2?warm[warm.size()/2]:(warm[warm.size()/2-1]+warm[warm.size()/2])*0.5)<<'\n';
        if(::getrusage(RUSAGE_SELF,&usage)==0){
            const auto ms=[](const timeval& t){return 1000.0*t.tv_sec+t.tv_usec/1000.0;};
            std::cout<<"process_peak_rss_kib="<<usage.ru_maxrss
                     <<"\nprocess_user_cpu_ms="<<ms(usage.ru_utime)
                     <<"\nprocess_system_cpu_ms="<<ms(usage.ru_stime)<<'\n';
        }
        print_score("primary",primary,source.size());
        if(digest)std::cout<<"output_sha256="<<g_checksum_get_string(digest.get())<<'\n';
        if(r.mode==Mode::hybrid){print_score("paired_nmt",nmt_paired,source.size());print_score("paired_llm",llm_paired,source.size());}
        if(roundtrip){
            print_score("roundtrip_diagnostic",roundtrip_metric,source.size());
            std::cout<<"roundtrip_exact_rows="<<reverse_exact
                     <<"\nroundtrip_reverse_failed="<<reverse_failed
                     <<"\nroundtrip_reverse_request_ms="<<reverse_ms
                     <<"\nroundtrip_is_not_semantic_accuracy=true\n";
        }
        return failed||incomplete||reverse_failed?1:0;
    }catch(const std::exception& e){std::cerr<<"Benchmark failed: "<<e.what()<<'\n';return 2;}
}
