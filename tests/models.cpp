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
        std::ofstream(partial)<<"partial";
        auto partial_status=manager.inspect(1,{});
        check(partial_status.error.empty()&&partial_status.text.find("7 / ")!=std::string::npos&&partial_status.text.find("unverified")!=std::string::npos);
        std::filesystem::remove(partial);
        std::filesystem::create_symlink(outside,partial);
        check(!manager.inspect(1,{}).error.empty());
        check(!manager.download(1,true,{},{}).error.empty());
        check(std::filesystem::file_size(outside)==4);
        std::ofstream(p)<<"installed";
        check(!manager.remove(1,{}).error.empty());
        check(std::filesystem::exists(p)&&std::filesystem::file_size(outside)==4);
        std::filesystem::remove(p);
        std::filesystem::remove(partial);
        const auto installed_nmt=uft::catalog::installed(storage.root(),0);
        const auto staging_nmt=installed_nmt.parent_path()/".uft-nllb-partial";
        std::filesystem::create_directory(installed_nmt);
        std::filesystem::create_directory(staging_nmt);
        std::ofstream(installed_nmt/"config.json")<<"keep";
        std::ofstream(staging_nmt/"unexpected")<<"keep";
        check(!manager.remove(0,{}).error.empty());
        check(std::filesystem::exists(installed_nmt/"config.json")&&std::filesystem::exists(staging_nmt/"unexpected"));
        std::filesystem::remove(staging_nmt/"unexpected");
        check(manager.remove(0,{}).error.empty());
        check(!std::filesystem::exists(installed_nmt)&&!std::filesystem::exists(staging_nmt));
        std::filesystem::create_directory(staging_nmt);
        std::ofstream(staging_nmt/"config.json")<<"abc";
        partial_status=manager.inspect(0,{});
        check(partial_status.error.empty()&&partial_status.text.find("3 / ")!=std::string::npos&&partial_status.text.find("unverified")!=std::string::npos);
        std::ofstream(staging_nmt/"unexpected")<<"keep";
        check(!manager.inspect(0,{}).error.empty());
        std::filesystem::remove(staging_nmt/"unexpected");
        check(manager.remove(0,{}).error.empty());
        // A bad later asset must fail before opening/downloading model.bin.
        std::filesystem::create_directory(staging_nmt);
        std::filesystem::create_symlink(outside,staging_nmt/"config.json");
        check(!manager.download(0,true,{},{}).error.empty());
        check(!std::filesystem::exists(staging_nmt/"model.bin"));
        check(std::filesystem::file_size(outside)==4);
        std::filesystem::remove(staging_nmt/"config.json");
        check(manager.remove(0,{}).error.empty());
        const auto dir=std::filesystem::path(tmp)/"local";
        std::filesystem::create_directory(dir);
        check(!manager.import_directory(1,dir,true,{},{}).error.empty());
        check(!manager.import_directory(0,dir,false,{},{}).error.empty());
        check(!manager.import_directory(0,dir,true,{},{}).error.empty());
        check(manager.import_directory(0,dir,true,stop.get_token(),{}).cancelled);
        std::filesystem::create_directory_symlink(dir,std::filesystem::path(tmp)/"linked");
        check(!manager.import_directory(0,std::filesystem::path(tmp)/"linked",true,{},{}).error.empty());
        std::ofstream(dir/"unexpected")<<"keep";
        check(!manager.import_directory(0,dir,true,{},{}).error.empty());
        check(std::filesystem::exists(dir/"unexpected"));
        std::filesystem::remove(dir/"unexpected");
        // All sizes match, but metadata contents are invalid. The first
        // checksum failure must remove private staging and preserve source.
        for(const auto& a:uft::catalog::marian_assets){
            std::ofstream(dir/a.name,std::ios::binary).put('\0');
            std::filesystem::resize_file(dir/a.name,a.size);
        }
        check(!manager.import_directory(uft::catalog::marian_index,dir,true,{},{}).error.empty());
        check(!std::filesystem::exists(uft::catalog::installed(storage.root(),uft::catalog::marian_index)));
        for(const auto& e:std::filesystem::directory_iterator(storage.root()/"Models/NMT"))
            check(!e.path().filename().string().starts_with(".uft-directory-import."));
        for(const auto& a:uft::catalog::marian_assets)check(std::filesystem::file_size(dir/a.name)==a.size);
        const auto nmt=uft::catalog::installed(storage.root(),0);
        std::filesystem::create_directory(nmt);
        std::ofstream(nmt/"unexpected")<<"keep";
        check(!manager.remove(0,{}).error.empty());
        check(std::filesystem::exists(nmt/"unexpected"));
        std::filesystem::remove_all(tmp);
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';std::filesystem::remove_all(tmp);return 1;}
}
