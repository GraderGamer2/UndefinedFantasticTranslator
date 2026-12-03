#include "nmt.hpp"
#include "model_manager.hpp"
#include "model_catalog.hpp"
#include "evaluation.hpp"
#include "bleu.hpp"
#include "evaluation_input.hpp"
#include "quality.hpp"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <cstdlib>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
namespace {
void compare_models(const std::filesystem::path& nllb,const std::filesystem::path& marian,
                    const std::filesystem::path& source,const std::filesystem::path& reference){
    const auto input=uft::evaluation_input::lines(source),refs=uft::evaluation_input::lines(reference);
    if(input.size()!=refs.size()||input.size()>64)throw std::runtime_error("Invalid paired comparison corpus.");
    for(std::size_t i=0;i<input.size();++i){
        if(input[i].size()>4096||refs[i].size()>4096||
           !uft::quality::has_text(input[i])||!uft::quality::has_text(refs[i]))
            throw std::runtime_error("Paired diagnostic requires short valid nonblank rows.");
    }
    uft::NllbEngine engine(nllb,marian);
    uft::Controller controller(&engine);
    struct Run {
        std::vector<std::string> outputs;
        std::vector<double> times;
        unsigned failed=0,flags=0;
    };
    auto run=[&](uft::NmtModel model){
        Run result;
        uft::Request r;r.source="en";r.target="id";r.resources.cpu_threads=2;r.resources.nmt_model=model;
        for(const auto& line:input){
            r.text=line;
            const auto begin=std::chrono::steady_clock::now();
            auto out=controller.translate(r);
            result.times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
            if(out.cancelled||!out.error.empty()||out.text.size()>128*1024||!uft::quality::has_text(out.text)){
                ++result.failed;result.outputs.emplace_back();continue;
            }
            const auto e=uft::quality::compare(line,out.text,"en","id");
            if(!e.numbers||!e.acronyms||!e.placeholders||!e.line_breaks)++result.flags;
            result.outputs.push_back(std::move(out.text));
        }
        controller.release_models();
        return result;
    };
    // Sequential single-engine residency, same host and references.
    auto a=run(uft::NmtModel::nllb),b=run(uft::NmtModel::marian_en_id);
    uft::evaluation::Chrf ca,cb;
    uft::evaluation::Bleu ba,bb;
    unsigned exact=0;
    for(std::size_t i=0;i<input.size();++i){
        if(a.outputs[i].empty()||b.outputs[i].empty())continue;
        ca.add(a.outputs[i],refs[i]);cb.add(b.outputs[i],refs[i]);
        ba.add(a.outputs[i],refs[i]);bb.add(b.outputs[i],refs[i]);
        if(a.outputs[i]==b.outputs[i])++exact;
    }
    std::cout<<std::fixed<<std::setprecision(3)
             <<"paired_nmt_rows="<<ca.segments()<<'/'<<input.size()
             <<"\npaired_nmt_exact_agreement_rows="<<exact<<'\n';
    auto report=[&](const char* label,const Run& r,const uft::evaluation::Chrf& metric,const uft::evaluation::Bleu& bleu){
        std::cout<<label<<"_failed="<<r.failed<<"\n"<<label<<"_flagged="<<r.flags
                 <<"\n"<<label<<"_first_request_ms="<<r.times.front()<<'\n';
        if(r.times.size()>1){
            auto warm=std::vector<double>(r.times.begin()+1,r.times.end());
            std::sort(warm.begin(),warm.end());
            const auto mid=warm.size()/2;
            std::cout<<label<<"_warm_median_request_ms="<<(warm.size()%2?warm[mid]:(warm[mid-1]+warm[mid])/2)<<'\n';
        }
        if(metric.segments()==input.size())std::cout<<label<<"_paired_chrf2="<<metric.score()<<'\n';
        else if(metric.segments())std::cout<<label<<"_partial_paired_chrf2_not_comparable="<<metric.score()<<'\n';
        else std::cout<<label<<"_paired_chrf2=NA\n";
        if(metric.segments()==input.size())std::cout<<label<<"_paired_bleu_13a="<<bleu.score()<<'\n';
        else if(metric.segments())std::cout<<label<<"_partial_paired_bleu_13a_not_comparable="<<bleu.score()<<'\n';
        else std::cout<<label<<"_paired_bleu_13a=NA\n";
    };
    report("nllb",a,ca,ba);report("marian",b,cb,bb);
    // No corpus text, ranking, or per-model peak RSS claims from this shared process.
    if(a.failed||b.failed)throw std::runtime_error("Paired NMT diagnostic had incomplete coverage.");
}
}
int main(int argc,char** argv){
    if((argc!=2&&argc!=6)||std::string_view(argv[1])!="--accept-model-terms"||
       (argc==6&&std::string_view(argv[2])!="--compare"))return 2;
    ::umask(0077);
    char tmp[]="/tmp/uft-marian-test-XXXXXX";
    if(!mkdtemp(tmp))return 1;
    try{
        uft::Storage storage(tmp);storage.redirect_caches();
        uft::ModelManager manager(storage.root());
        const auto index=uft::catalog::marian_index;
        auto require=[](bool ok){if(!ok)throw std::runtime_error("Marian runtime regression");};
        // Interrupt the native HTTPS download after small metadata assets
        // and a few MB of weights. Assert real partial bytes, then resume.
        // This exercises both redirect handling and the Content-Range path.
        std::stop_source stop;
        auto interrupted=manager.download(index,true,stop.get_token(),[&](double f){
            if(f>=0.05)stop.request_stop();
        });
        if(!interrupted.error.empty())throw std::runtime_error("Initial transfer: "+interrupted.error);
        require(interrupted.cancelled);
        const auto dest=uft::catalog::installed(storage.root(),index);
        const auto partial=dest.parent_path()/".uft-marian-partial";
        require(!std::filesystem::exists(dest));
        require(std::filesystem::file_size(partial/"config.json")==uft::catalog::marian_assets[0].size);
        require(std::filesystem::file_size(partial/"shared_vocabulary.json")==uft::catalog::marian_assets[1].size);
        const auto bytes=std::filesystem::file_size(partial/"model.bin");
        require(bytes>0&&bytes<uft::catalog::marian_assets[2].size);
        std::cout<<"marian_interrupted_partial_bytes="<<bytes<<'\n';
        const auto pending=manager.inspect(index,{});
        require(pending.error.empty()&&pending.text.find("Partial download:")!=std::string::npos&&pending.text.find("unverified")!=std::string::npos);
        const auto result=manager.download(index,true,{},{});
        if(!result.error.empty())throw std::runtime_error(result.error);
        require(!result.cancelled&&manager.inspect(index,{}).text.starts_with("Installed"));
        require(!std::filesystem::exists(partial));
        std::cout<<"marian_live_resume=passed\n";
        uft::NllbEngine engine(uft::catalog::installed(storage.root(),0),uft::catalog::installed(storage.root(),index));
        uft::Controller c(&engine);
        uft::Request r;r.source="en";r.target="id";r.text="Good morning.";
        r.resources.cpu_threads=2;r.resources.nmt_model=uft::NmtModel::marian_en_id;
        auto translated=c.translate(r);
        if(!translated.error.empty())throw std::runtime_error(translated.error);
        require(!translated.text.empty()&&translated.text!=r.text&&!translated.warnings.empty());
        auto single=translated.text;
        r.text="  Good morning.\r\nGood morning." ;translated=c.translate(r);
        require(translated.error.empty()&&translated.text=="  "+single+"\r\n"+single);
        r.text="\u3000Good morning.\u00a0\u0085\u2002\u202f\u2028Good morning.\u2029\tGood morning.\u205f";
        translated=c.translate(r);
        require(translated.error.empty()&&translated.text=="\u3000"+single+"\u00a0\u0085\u2002\u202f\u2028"+single+"\u2029\t"+single+"\u205f");
        std::cout<<"marian_unicode_line_and_space_preservation=passed\n";
        r.source="id";r.target="en";require(!c.translate(r).error.empty());
        r.source="en";r.target="id";r.resources.nmt_model=uft::NmtModel::nllb;
        require(!c.translate(r).error.empty()); // no NLLB fixture, must not silently reuse Marian
        c.release_models();
        // Reuse the already downloaded exact package as a local source.
        const auto local=std::filesystem::path(tmp)/"local-original";
        std::filesystem::rename(dest,local);
        std::stop_source import_stop;
        const auto aborted=manager.import_directory(index,local,true,import_stop.get_token(),[&](double f){
            if(f>=0.05)import_stop.request_stop();
        });
        require(aborted.cancelled&&!std::filesystem::exists(dest));
        for(const auto& e:std::filesystem::directory_iterator(dest.parent_path()))
            require(!e.path().filename().string().starts_with(".uft-directory-import."));
        const auto imported=manager.import_directory(index,local,true,{},{});
        if(!imported.error.empty())throw std::runtime_error(imported.error);
        require(!imported.cancelled&&manager.inspect(index,{}).text.starts_with("Installed"));
        for(const auto& a:uft::catalog::marian_assets)
            require(std::filesystem::file_size(local/a.name)==a.size);
        require(!manager.import_directory(index,local,true,{},{}).error.empty());
        r.resources.nmt_model=uft::NmtModel::marian_en_id;r.text="Good morning.";
        require(c.translate(r).text==single);
        c.release_models();
        if(argc==6)compare_models(argv[3],dest,argv[4],argv[5]);
        require(manager.remove(index,{}).error.empty());
        require(std::filesystem::exists(local/"model.bin"));
        std::cout<<"marian_local_import=passed\n";
        require(!std::filesystem::exists(uft::catalog::installed(storage.root(),index)));
        std::filesystem::remove_all(tmp);std::cout<<"marian_runtime_smoke=passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';std::filesystem::remove_all(tmp);return 1;}
}
