#include "asset_reader.hpp"
#include <cstdlib>
#include <fstream>
#include <string>
#include <iostream>
namespace fs=std::filesystem;
using uft::asset_reader::read_exact;
int main(){
    char tmp[]="/tmp/uft-asset-reader-XXXXXX";
    if(!::mkdtemp(tmp))return 1;
    auto check=[](bool ok){if(!ok)throw std::runtime_error("Asset reader regression");};
    const auto root=fs::path(tmp),file=root/"model";
    auto noop=[]{};
    auto ignore=[](std::string_view){};
    auto rejects=[&](const fs::path& path,std::uintmax_t size){
        try{read_exact(path,size,noop,ignore);}
        catch(const std::runtime_error&){return true;}
        return false;
    };
    try{
        const std::string original(300000,'x');
        std::ofstream(file,std::ios::binary)<<original;
        std::string received;
        unsigned chunks=0;
        read_exact(file,original.size(),noop,[&](std::string_view v){received+=v;++chunks;});
        check(received==original&&chunks==3);
        check(rejects(file,original.size()-1)&&rejects(file,original.size()+1));
        fs::create_symlink(file,root/"link");
        check(rejects(root/"link",original.size()));
        check(::mkfifo((root/"fifo").c_str(),0600)==0);
        check(rejects(root/"fifo",0)&&rejects(root,0));
        bool refused=false;
        try{read_exact(file,original.size(),noop,[&](std::string_view){
            std::ofstream(file,std::ios::app)<<'y';
        });}catch(const std::runtime_error&){refused=true;}
        check(refused);
        fs::resize_file(file,original.size());
        refused=false;
        try{read_exact(file,original.size(),noop,[&](std::string_view){
            fs::rename(file,root/"old");std::ofstream(file,std::ios::binary)<<original;
        });}catch(const std::runtime_error&){refused=true;}
        check(refused);
        bool stopped=false;
        unsigned calls=0;
        try{read_exact(file,original.size(),[&]{if(++calls==3)throw 42;},ignore);}
        catch(int x){stopped=x==42;}
        check(stopped);
        fs::remove_all(root);return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';fs::remove_all(root);return 1;}
}
