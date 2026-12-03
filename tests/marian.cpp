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
        c.release_models();require(manager.remove(index,{}).error.empty());
        require(std::filesystem::exists(local/"model.bin"));
        std::cout<<"marian_local_import=passed\n";
        require(!std::filesystem::exists(uft::catalog::installed(storage.root(),index)));
        std::filesystem::remove_all(tmp);std::cout<<"marian_runtime_smoke=passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';std::filesystem::remove_all(tmp);return 1;}
}
