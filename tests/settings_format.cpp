#include "settings_format.hpp"
#include <stdexcept>
int main(){
    using namespace uft;
    using namespace uft::settings_format;
    auto check=[](bool v){if(!v)throw std::runtime_error("Settings format regression");};
    const std::string v1="version=1\nsource=3\ntarget=0\nmode=2\nthreads=4\nquant=2\nretain=0\n";
    auto s=parse(v1);
    check(s==Settings{3,0,2,4,2,false,0});
    s.nmt_model=1;
    check(parse(serialize(s))==s);
    check(serialize(s).starts_with("version=2\n"));
    auto rejects=[&](std::string v){
        try{(void)parse(v);}catch(const std::runtime_error&){return true;}
        return false;
    };
    check(rejects(v1+"nmt_model=1\n"));
    check(rejects("version=2\n"));
    check(rejects(v1.substr(0,v1.size()-1)));
    check(rejects(v1+"extra\n"));
    auto bad=serialize(s);bad.replace(bad.find("nmt_model=1"),11,"nmt_model=2");
    check(rejects(bad));
    bad=serialize(s);bad.replace(bad.find("version=2"),9,"version=9");
    check(rejects(bad));
    bad=serialize(s);bad.replace(bad.find("threads=4"),9,"threads=0");
    check(rejects(bad));
    check(rejects("version=\n"));
    check(rejects("version=4294967296\n"));
    check(parse(serialize(Settings{}))==Settings{});
}
