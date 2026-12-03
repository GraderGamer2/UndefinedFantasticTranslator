#include "nmt.hpp"
#include "model_manager.hpp"
#include "model_catalog.hpp"
#include <iostream>
#include <cstdlib>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
int main(int argc,char** argv){
    if(argc!=2||std::string_view(argv[1])!="--accept-model-terms")return 2;
    ::umask(0077);
    char tmp[]="/tmp/uft-marian-test-XXXXXX";
    if(!mkdtemp(tmp))return 1;
    try{
        uft::Storage storage(tmp);storage.redirect_caches();
        uft::ModelManager manager(storage.root());
        const auto index=uft::catalog::marian_index;
        auto require=[](bool ok){if(!ok)throw std::runtime_error("Marian runtime regression");};
        const auto result=manager.download(index,true,{},{});
        if(!result.error.empty())throw std::runtime_error(result.error);
        require(!result.cancelled&&manager.inspect(index,{}).text.starts_with("Installed"));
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
        r.source="id";r.target="en";require(!c.translate(r).error.empty());
        r.source="en";r.target="id";r.resources.nmt_model=uft::NmtModel::nllb;
        require(!c.translate(r).error.empty()); // no NLLB fixture, must not silently reuse Marian
        c.release_models();require(manager.remove(index,{}).error.empty());
        require(!std::filesystem::exists(uft::catalog::installed(storage.root(),index)));
        std::filesystem::remove_all(tmp);std::cout<<"marian_runtime_smoke=passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';std::filesystem::remove_all(tmp);return 1;}
}
