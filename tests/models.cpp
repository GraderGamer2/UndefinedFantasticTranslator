#include "model_manager.hpp"
#include "model_catalog.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sys/stat.h>
#include <unistd.h>
int main(){
    ::umask(0077);
    char tmp[]="/tmp/uft-manager-XXXXXX";
    if(!mkdtemp(tmp))return 1;
    try{
        uft::Storage storage(tmp);
        uft::ModelManager manager(storage.root());
        const auto check=[](bool x){if(!x)throw std::runtime_error("model manager regression failed");};
        check(!manager.download(0,false,{},{}).error.empty());
        check(!manager.inspect(100,{}).error.empty());
        check(manager.inspect(0,{}).text.starts_with("Not installed"));
        std::stop_source stop;stop.request_stop();
        check(manager.download(0,true,stop.get_token(),{}).cancelled);
        check(manager.search("test",stop.get_token()).cancelled);
        check(manager.inspect(uft::catalog::marian_index,{}).text.starts_with("Not installed"));
        check(!manager.download(uft::catalog::marian_index,false,{},{}).error.empty());
        check(!manager.import_gguf(uft::catalog::marian_index,"/tmp/test",true,{},{}).error.empty());
        check(manager.remove(uft::catalog::marian_index,{}).error.empty());
        const auto p=uft::catalog::installed(storage.root(),1);
        std::ofstream(p)<<"invalid";
        check(!manager.inspect(1,{}).error.empty());
        check(!manager.download(1,true,{},{}).error.empty());
        check(manager.remove(1,{}).error.empty());
        check(!std::filesystem::exists(p));
        const auto outside=std::filesystem::path(tmp)/"outside";
        std::ofstream(outside)<<"keep";
        std::filesystem::create_symlink(outside,p);
        check(!manager.remove(1,{}).error.empty());
        check(std::filesystem::exists(outside));
        std::filesystem::remove(p);
        check(!manager.import_gguf(1,outside,false,{},{}).error.empty());
        check(!manager.import_gguf(0,outside,true,{},{}).error.empty());
        check(!manager.import_gguf(1,outside,true,{},{}).error.empty());
        check(!std::filesystem::exists(p));
        check(manager.import_gguf(1,outside,true,stop.get_token(),{}).cancelled);
        const auto partial=p.parent_path()/("."+p.filename().string()+".partial");
        std::filesystem::create_symlink(outside,partial);
        check(!manager.download(1,true,{},{}).error.empty());
        check(std::filesystem::file_size(outside)==4);
        std::filesystem::remove(partial);
        const auto nmt=uft::catalog::installed(storage.root(),0);
        std::filesystem::create_directory(nmt);
        std::ofstream(nmt/"unexpected")<<"keep";
        check(!manager.remove(0,{}).error.empty());
        check(std::filesystem::exists(nmt/"unexpected"));
        std::filesystem::remove_all(tmp);
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';std::filesystem::remove_all(tmp);return 1;}
}
