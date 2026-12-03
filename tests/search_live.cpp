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
    return 0;
}
