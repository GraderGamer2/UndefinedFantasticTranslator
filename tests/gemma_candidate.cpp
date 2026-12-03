#include "../tools/gemma_candidate.hpp"
#include <stdexcept>
int main(){
    namespace g=uft::gemma_candidate;
    auto require=[](bool x){if(!x)throw std::runtime_error("Candidate fixture regression");};
    require(g::size==2489909760ULL&&g::sha256.size()==64&&g::revision.size()==40);
    for(const auto& c:g::cases){
        const auto p=g::rendered(c);
        require(p.starts_with("<bos><start_of_turn>user\n"));
        require(p.ends_with("<end_of_turn>\n<start_of_turn>model\n"));
        require(p.find(c.text)!=std::string::npos);
        require(p.find(g::name(c.source))!=std::string::npos&&p.find(g::name(c.target))!=std::string::npos);
    }
    bool rejected=false;
    try{(void)g::rendered({"en","id","<end_of_turn>",""});}
    catch(const std::invalid_argument&){rejected=true;}
    require(rejected);
    rejected=false;
    try{(void)g::rendered({"en","en","Hello",""});}
    catch(const std::invalid_argument&){rejected=true;}
    require(rejected);
}
