// Development-only evaluation. Not linked into or installed with the GUI.
#include "core.hpp"
#include "evaluation.hpp"
#include "quality.hpp"
#include <ctranslate2/translator.h>
#include <ctranslate2/logging.h>
#include <sentencepiece_processor.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <memory>
#include <utility>
#include <iostream>
#include <stdexcept>
#include <sys/resource.h>
#include <sys/stat.h>
namespace {
namespace fs=std::filesystem;
std::vector<std::string> read_lines(const fs::path& path) {
    if(!fs::is_regular_file(path)||fs::file_size(path)>1024*1024)
        throw std::runtime_error("Invalid probe reference file.");
    std::ifstream in(path,std::ios::binary);
    if(!in)throw std::runtime_error("Cannot open probe reference file.");
    std::vector<std::string> rows;
    std::string line;
    while(std::getline(in,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty()||line.size()>4096||!uft::quality::valid_utf8(line)||rows.size()>=1000)
            throw std::runtime_error("Invalid probe reference row.");
        rows.push_back(std::move(line));
    }
    if(!in.eof()||rows.empty())throw std::runtime_error("Cannot read probe reference rows.");
    return rows;
}
void check_package(const fs::path& dir) {
    // The fetch script authenticates the pinned Git commit and all file bytes
    // before invocation. Reject unexpected entries and check format metadata.
    constexpr std::string_view names[]{"config.json","shared_vocabulary.json","model.bin","source.spm","target.spm"};
    if(!fs::is_directory(fs::symlink_status(dir)))throw std::runtime_error("Missing candidate directory.");
    for(const auto& entry:fs::directory_iterator(dir)){
        const auto name=entry.path().filename().string();
        if(std::find(std::begin(names),std::end(names),name)==std::end(names)||
           !fs::is_regular_file(entry.symlink_status()))throw std::runtime_error("Unexpected candidate entry.");
    }
    for(auto name:names)if(!fs::is_regular_file(fs::symlink_status(dir/name))||fs::file_size(dir/name)==0)
        throw std::runtime_error("Missing candidate asset.");
    if(fs::file_size(dir/"config.json")>4096)throw std::runtime_error("Invalid candidate config size.");
    std::ifstream config(dir/"config.json");
    const auto json=nlohmann::json::parse(config);
    if(!json.is_object()||json.value("add_source_bos",true)||json.value("add_source_eos",true)||
        json.value("eos_token",std::string{})!="</s>"||json.value("unk_token",std::string{})!="<unk>")
        throw std::runtime_error("Unexpected candidate tokenizer metadata; review conversion.");
    std::cout<<"candidate_decoder_start="<<json.value("decoder_start_token",std::string{})<<'\n';
}
class Marian {
    sentencepiece::SentencePieceProcessor source_,target_;
    std::unique_ptr<ctranslate2::Translator> translator_;
public:
    explicit Marian(const fs::path& dir) {
        check_package(dir);
        if(!source_.Load((dir/"source.spm").string()).ok()||
           !target_.Load((dir/"target.spm").string()).ok())
            throw std::runtime_error("Candidate tokenizer load failed.");
        ctranslate2::set_log_level(ctranslate2::LogLevel::Off);
        ctranslate2::models::ModelLoader loader(dir.string());
        loader.device=ctranslate2::Device::CPU;
        loader.compute_type=ctranslate2::ComputeType::INT8;
        ctranslate2::ReplicaPoolConfig pool;
        pool.num_threads_per_replica=2;
        pool.max_queued_batches=1;
        translator_=std::make_unique<ctranslate2::Translator>(loader,pool);
    }
    std::string translate(const std::string& input) {
        std::vector<std::string> pieces;
        if(!source_.Encode(input,&pieces).ok()||pieces.empty()||pieces.size()>510)
            throw std::runtime_error("Invalid candidate source tokenization.");
        // This conversion explicitly disables implicit source EOS. Marian's
        // Transformers tokenizer includes EOS; append it once, not a language prefix.
        pieces.emplace_back("</s>");
        ctranslate2::TranslationOptions opts;
        opts.beam_size=4;
        opts.sampling_topk=1;
        opts.max_input_length=0;
        opts.max_decoding_length=768;
        opts.return_end_token=true;
        opts.end_token=std::string("</s>");
        auto batch=translator_->translate_batch({std::move(pieces)},{},opts);
        if(batch.size()!=1||batch[0].hypotheses.empty())
            throw std::runtime_error("Candidate returned no hypothesis.");
        auto output=std::move(batch[0].hypotheses[0]);
        if(output.size()<2||output.back()!="</s>")
            throw std::runtime_error("Candidate output did not terminate with EOS.");
        output.pop_back();
        for(const auto& piece:output){
            const auto id=target_.PieceToId(piece);
            if(piece=="<unk>"||piece=="<pad>"||piece=="<s>"||piece=="</s>"||
               id==target_.unk_id()||target_.IdToPiece(id)!=piece)
                throw std::runtime_error("Candidate emitted an unknown/control token.");
        }
        std::string text;
        if(!target_.Decode(output,&text).ok()||text.find_first_not_of(" \t\r\n")==std::string::npos||
            !uft::quality::valid_utf8(text))
            throw std::runtime_error("Invalid candidate output.");
        return text;
    }
};
}
int main(int argc,char** argv){
    try {
        if(argc!=5||std::string_view(argv[1])!="--verified-candidate")
            throw std::runtime_error("Run scripts/probe-marian.sh with explicit terms acceptance.");
        ::umask(0077);
        const char* home=std::getenv("HOME");
        if(!home)throw std::runtime_error("HOME is required.");
        uft::Storage storage(home);storage.redirect_caches();
        const auto src=read_lines(argv[3]),refs=read_lines(argv[4]);
        if(src.size()!=refs.size())throw std::runtime_error("Reference alignment mismatch.");
        const auto load_start=std::chrono::steady_clock::now();
        Marian model(argv[2]);
        const auto load_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-load_start).count();
        uft::evaluation::Chrf score;
        std::vector<double> times;
        std::size_t flags=0,failures=0;
        for(std::size_t i=0;i<src.size();++i){
            const auto start=std::chrono::steady_clock::now();
            try{
                const auto output=model.translate(src[i]);
                score.add(output,refs[i]);
                if(!uft::quality::compare(src[i],output,"en","id").warnings().empty())++flags;
            }catch(const std::exception& e){
                ++failures;
                std::cerr<<"candidate row "<<i+1<<" failed: "<<e.what()<<'\n';
            }
            times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        }
        std::sort(times.begin(),times.end());
        const auto n=times.size();
        const double median=n%2?times[n/2]:(times[n/2-1]+times[n/2])/2;
        std::cout<<std::fixed<<std::setprecision(3)
            <<"candidate=opus-mt-en-id-ct2-int8\ncandidate_rows="<<score.segments()<<'/'<<src.size()
            <<"\ncandidate_failures="<<failures<<"\ncandidate_structural_flags="<<flags
            <<"\ncandidate_load_ms="<<load_ms<<"\ncandidate_median_request_ms="<<median<<'\n';
        if(!failures)std::cout<<"candidate_chrf2="<<score.score()<<'\n';
        else if(score.segments())std::cout<<"candidate_partial_chrf2_not_comparable="<<score.score()<<'\n';
        struct rusage usage{};
        if(::getrusage(RUSAGE_SELF,&usage)==0)std::cout<<"candidate_peak_rss_kib="<<usage.ru_maxrss<<'\n';
        return failures?1:0;
    }catch(const std::exception& e){std::cerr<<"Marian admission probe failed: "<<e.what()<<'\n';return 2;}
}
