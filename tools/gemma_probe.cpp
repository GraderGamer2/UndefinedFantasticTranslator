// Development-only admission gate. No app registry entry, no networking.
#include "gemma_candidate.hpp"
#include "core.hpp"
#include "quality.hpp"
#include "evaluation.hpp"
#include <llama.h>
#include <ggml-backend.h>
#include <glib.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
namespace {
namespace gc=uft::gemma_candidate;
namespace fs=std::filesystem;
using Tokens=std::vector<llama_token>;
using Model=std::unique_ptr<llama_model,decltype(&llama_model_free)>;
using Context=std::unique_ptr<llama_context,decltype(&llama_free)>;
using Sampler=std::unique_ptr<llama_sampler,decltype(&llama_sampler_free)>;
void require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void verify(const fs::path& path){
    require(fs::is_regular_file(fs::symlink_status(path))&&fs::file_size(path)==gc::size,"Wrong candidate file size/type.");
    std::ifstream in(path,std::ios::binary);
    require(static_cast<bool>(in),"Cannot read candidate.");
    std::unique_ptr<GChecksum,decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256),g_checksum_free);
    require(static_cast<bool>(hash),"Cannot initialize checksum.");
    std::array<char,128*1024> buf{};
    std::uintmax_t read=0;
    while(in.read(buf.data(),buf.size())||in.gcount()>0){
        const auto n=static_cast<std::uintmax_t>(in.gcount());
        require(n<=gc::size-read,"Candidate grew during verification.");
        read+=n;
        g_checksum_update(hash.get(),reinterpret_cast<const guchar*>(buf.data()),static_cast<gssize>(n));
    }
    require(!in.bad()&&in.eof()&&read==gc::size&&fs::file_size(path)==gc::size&&gc::sha256==g_checksum_get_string(hash.get()),"Candidate SHA-256 mismatch.");
}
Tokens tokenize(const llama_vocab* vocab,std::string_view text,bool special){
    const auto n=llama_tokenize(vocab,text.data(),static_cast<int32_t>(text.size()),nullptr,0,false,special);
    require(n<0&&n>=-2560,"Unexpected candidate token count.");
    Tokens tokens(static_cast<std::size_t>(-n));
    require(llama_tokenize(vocab,text.data(),static_cast<int32_t>(text.size()),tokens.data(),static_cast<int32_t>(tokens.size()),false,special)==static_cast<int32_t>(tokens.size()),"Candidate tokenization failed.");
    return tokens;
}
llama_token marker(const llama_vocab* vocab,std::string_view text){
    const auto ids=tokenize(vocab,text,true);
    require(ids.size()==1,"Candidate control marker is not a single token.");
    return ids.front();
}
Tokens safe_prompt(const llama_vocab* vocab,const gc::Case& c){
    const auto bos=marker(vocab,gc::bos),start=marker(vocab,gc::start),end=marker(vocab,gc::end);
    require(bos==llama_vocab_bos(vocab)&&bos!=start&&start!=end&&bos!=end,"Candidate control-token mapping mismatch.");
    Tokens ids{bos,start};
    auto append=[&](std::string_view plain){
        auto tokens=tokenize(vocab,plain,false);
        for(auto token:tokens)require(token>=0&&token<llama_vocab_n_tokens(vocab)&&!llama_vocab_is_control(vocab,token)&&!llama_vocab_is_eog(vocab,token),"Unexpected control token in plain prompt data.");
        ids.insert(ids.end(),tokens.begin(),tokens.end());
    };
    append(gc::body(c));ids.push_back(end);append("\n");ids.push_back(start);append("model\n");
    require(ids.size()<=2560,"Candidate prompt too long.");
    // Even independently encoded literal spans must match the full trusted
    // fixture tokenization; boundary-dependent tokenizer behavior is rejected.
    require(ids==tokenize(vocab,gc::rendered(c),true),"Safe-span/full-prompt tokenization mismatch.");
    return ids;
}
std::array<Tokens,gc::cases.size()> references(const fs::path& path){
    require(fs::is_regular_file(fs::symlink_status(path))&&fs::file_size(path)<=128*1024,"Invalid reference fixture.");
    std::ifstream in(path);
    std::string header,line;
    require(static_cast<bool>(std::getline(in,header))&&header=="uft-gemma-reference-v1 "+std::string(gc::original_revision),"Wrong reference fixture revision/header.");
    std::array<Tokens,gc::cases.size()> refs;
    for(std::size_t i=0;i<refs.size();++i){
        require(static_cast<bool>(std::getline(in,line))&&line.size()<=32768,"Missing/oversized reference row.");
        std::istringstream row(line);
        std::string source,target;
        require(static_cast<bool>(row>>source>>target)&&source==gc::cases[i].source&&target==gc::cases[i].target,"Reference case order mismatch.");
        std::string field;
        while(row>>field){
            llama_token token=0;
            const auto [ptr,err]=std::from_chars(field.data(),field.data()+field.size(),token);
            require(err==std::errc{}&&ptr==field.data()+field.size()&&token>=0&&refs[i].size()<2560,"Invalid reference token ID.");
            refs[i].push_back(token);
        }
        require(row.eof()&&!refs[i].empty(),"Invalid reference token list.");
    }
    require(!std::getline(in,line)&&in.eof(),"Unexpected reference fixture rows.");
    return refs;
}
struct Backend{
    Backend(){llama_log_set([](ggml_log_level,const char*,void*){},nullptr);llama_backend_init();}
    ~Backend(){llama_backend_free();}
};
Model load(const fs::path& path,bool vocab_only){
    auto params=llama_model_default_params();
    std::array<ggml_backend_dev_t,1> devices{};
    params.devices=devices.data();params.n_gpu_layers=0;
    params.split_mode=LLAMA_SPLIT_MODE_NONE;
    params.vocab_only=vocab_only;params.use_mmap=true;params.use_mlock=false;
    Model model(llama_model_load_from_file(path.c_str(),params),llama_model_free);
    require(static_cast<bool>(model),"Candidate cannot be loaded by the pinned llama.cpp.");
    std::array<char,32> arch{};
    require(llama_model_meta_val_str(model.get(),"general.architecture",arch.data(),arch.size())==6&&std::string_view(arch.data())=="gemma3","Unexpected candidate architecture.");
    return model;
}
std::string generate(llama_model* model,Tokens prompt){
    auto cp=llama_context_default_params();
    cp.n_ctx=4096;cp.n_batch=256;cp.n_ubatch=128;cp.n_seq_max=1;
    cp.n_threads=cp.n_threads_batch=2;cp.no_perf=true;cp.offload_kqv=false;cp.op_offload=false;
    Context ctx(llama_init_from_model(model,cp),llama_free);
    require(static_cast<bool>(ctx),"Cannot allocate candidate CPU context.");
    Sampler sampler(llama_sampler_init_greedy(),llama_sampler_free);
    require(static_cast<bool>(sampler),"Cannot allocate greedy sampler.");
    for(std::size_t pos=0;pos<prompt.size();){
        const auto n=std::min<std::size_t>(256,prompt.size()-pos);
        require(llama_decode(ctx.get(),llama_batch_get_one(prompt.data()+pos,static_cast<int32_t>(n)))==0,"Candidate prompt decode failed.");
        pos+=n;
    }
    const auto* vocab=llama_model_get_vocab(model);
    std::string output;
    for(unsigned i=0;i<256;++i){
        auto token=llama_sampler_sample(sampler.get(),ctx.get(),-1);
        require(token>=0&&token<llama_vocab_n_tokens(vocab),"Invalid generated token.");
        if(llama_vocab_is_eog(vocab,token)){
            require(uft::quality::valid_utf8(output)&&output.find_first_not_of(" \t\r\n")!=std::string::npos,"Invalid or empty candidate output.");
            return output;
        }
        require(!llama_vocab_is_control(vocab,token),"Unexpected generated control token.");
        std::array<char,4096> piece{};
        const auto n=llama_token_to_piece(vocab,token,piece.data(),piece.size(),0,false);
        require(n>=0&&static_cast<std::size_t>(n)<=piece.size()&&static_cast<std::size_t>(n)<=128*1024-output.size(),"Invalid/oversized token piece.");
        output.append(piece.data(),static_cast<std::size_t>(n));
        require(llama_decode(ctx.get(),llama_batch_get_one(&token,1))==0,"Candidate generation failed.");
    }
    throw std::runtime_error("Candidate did not terminate within 256 tokens; no partial output.");
}
}
int main(int argc,char** argv){
    try{
        require(argc==5&&std::string_view(argv[1])=="--accept-gemma-terms","Usage: uft_gemma_probe --accept-gemma-terms --tokenizer-only|--cpu-inference MODEL.gguf REFERENCE.ids");
        const std::string_view mode=argv[2];
        require(mode=="--tokenizer-only"||mode=="--cpu-inference","Unknown probe mode.");
        ::umask(0077);
        const auto path=fs::path(argv[3]);
        const auto refs=references(argv[4]);
        const auto* home=std::getenv("HOME");require(home!=nullptr,"HOME is required.");
        uft::Storage storage(home);storage.redirect_caches();
        verify(path);
        Backend backend;
        auto vocabulary=load(path,true);
        std::array<Tokens,gc::cases.size()> prompts;
        for(std::size_t i=0;i<prompts.size();++i){
            prompts[i]=safe_prompt(llama_model_get_vocab(vocabulary.get()),gc::cases[i]);
            require(prompts[i]==refs[i],"Official reference token IDs differ; candidate rejected.");
        }
        vocabulary.reset();
        std::cout<<"gemma_candidate_tokenizer_fixture_matches="<<prompts.size()<<'/'<<prompts.size()<<'\n';
        if(mode=="--tokenizer-only")return 0;
        // Conservative CPU guard; available physical pages are only an estimate.
        const auto pages=::sysconf(_SC_AVPHYS_PAGES),page_size=::sysconf(_SC_PAGESIZE);
        require(pages>0&&page_size>0&&static_cast<long double>(pages)*page_size>=gc::size+2ULL*1024*1024*1024,"Insufficient reported available physical memory for CPU probe.");
        const auto begin=std::chrono::steady_clock::now();
        auto model=load(path,false);
        require(llama_model_n_ctx_train(model.get())>=4096,"Candidate context capacity is too small.");
        const auto loaded=std::chrono::steady_clock::now();
        uft::evaluation::Chrf score;
        std::size_t flags=0;
        for(std::size_t i=0;i<prompts.size();++i){
            const auto text=generate(model.get(),safe_prompt(llama_model_get_vocab(model.get()),gc::cases[i]));
            score.add(text,gc::cases[i].reference);
            if(!uft::quality::compare(gc::cases[i].text,text,gc::cases[i].source,gc::cases[i].target).warnings().empty())++flags;
        }
        const auto finished=std::chrono::steady_clock::now();
        std::cout<<"gemma_candidate_rows="<<score.segments()<<'/'<<prompts.size()
                 <<"\ngemma_candidate_chrf2_illustrative="<<score.score()
                 <<"\ngemma_candidate_structural_flags="<<flags
                 <<"\ngemma_candidate_load_ms="<<std::chrono::duration<double,std::milli>(loaded-begin).count()
                 <<"\ngemma_candidate_inference_total_ms="<<std::chrono::duration<double,std::milli>(finished-loaded).count()<<'\n';
        struct rusage usage{};
        if(::getrusage(RUSAGE_SELF,&usage)==0)std::cout<<"gemma_candidate_peak_rss_kib="<<usage.ru_maxrss<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"TranslateGemma candidate rejected: "<<e.what()<<'\n';return 1;}
}
