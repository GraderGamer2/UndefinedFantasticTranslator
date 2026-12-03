#include "model_manager.hpp"
#include <iostream>
#include <string_view>
int main(int argc,char** argv){
    if(argc!=2||std::string_view(argv[1])!="--allow-network")return 2;
    // Search never accesses model storage; no model download or license acceptance.
    uft::ModelManager manager(std::filesystem::path{});
    const auto result=manager.search("manancode/opus-mt-en-id-ctranslate2-android",{});
    if(result.cancelled||!result.error.empty()||result.text.find("OPUS-MT English to Indonesian")==std::string::npos){
        std::cerr<<"Live registered repository search failed: "<<result.error<<'\n';return 1;
    }
    std::cout<<"registered_search_smoke=passed\n";
    // A broad public query should exercise the real Hub Link header, without
    // downloading weights or assuming any particular repository ranking.
    const auto broad=manager.search("opus-mt",{});
    bool multiple=false;
    for(unsigned pages=2;pages<=5;++pages){
        if(broad.text.starts_with("Registered repository matches ("+std::to_string(pages)+" page(s)): ")){
            multiple=true;std::cout<<"registered_search_pages="<<pages<<'\n';break;
        }
    }
    const bool clean_end=broad.text.ends_with("Only exact registered repositories are shown.")||
        broad.text.ends_with("Search incomplete: five-page cap reached. More matches may exist.");
    if(broad.cancelled||!broad.error.empty()||!multiple||!clean_end){
        std::cerr<<"Live multi-page registered search not verified.\n";return 1;
    }
    std::cout<<"registered_search_live_pagination=passed\n";
    return 0;
}
