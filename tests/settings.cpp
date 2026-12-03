#include "settings.hpp"
#include "core.hpp"
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
int main(){
    ::umask(0077);
    char path[]="/tmp/uft-settings-XXXXXX";
    if(!mkdtemp(path))return 1;
    try{
        uft::Storage storage(path);const auto root=storage.root();
        const auto check=[](bool v){if(!v)throw std::runtime_error("settings regression failed");};
        check(uft::load_settings(root)==uft::Settings{});
        uft::Settings s{3,0,2,4,2,false};
        uft::save_settings(root,s);check(uft::load_settings(root)==s);
        s.threads=12;s.nmt_model=1;uft::save_settings(root,s);check(uft::load_settings(root)==s);
        auto invalid=s;invalid.threads=0;bool refused=false;
        try{uft::save_settings(root,invalid);}catch(const std::runtime_error&){refused=true;}
        check(refused&&uft::load_settings(root)==s);
        auto p=root/"Config/preferences-v1";
        std::ofstream(p,std::ios::trunc)<<"version=999\n";
        refused=false;try{(void)uft::load_settings(root);}catch(const std::runtime_error&){refused=true;}check(refused);
        std::filesystem::remove(p);
        const auto outside=std::filesystem::path(path)/"outside";std::ofstream(outside)<<"keep";
        std::filesystem::create_symlink(outside,p);
        refused=false;try{uft::save_settings(root,s);}catch(const std::runtime_error&){refused=true;}
        check(refused&&std::filesystem::file_size(outside)==4);
        refused=false;try{(void)uft::load_settings(root);}catch(const std::runtime_error&){refused=true;}check(refused);
        check(uft::load_dictionary(root,"en","id").empty());
        const std::string dictionary="\u3000CPU => prosesor\u2028持続可能性 => keberlanjutan\u2029";
        uft::save_dictionary(root,"en","id",dictionary);
        check(uft::load_dictionary(root,"en","id")==dictionary);
        check(uft::load_dictionary(root,"id","en").empty());
        refused=false;try{uft::save_dictionary(root,"en","id","bad line");}catch(const std::invalid_argument&){refused=true;}
        check(refused&&uft::load_dictionary(root,"en","id")==dictionary);
        refused=false;try{uft::save_dictionary(root,"../outside","id",dictionary);}catch(const std::invalid_argument&){refused=true;}
        check(refused);
        uft::save_dictionary(root,"en","id","");
        check(uft::load_dictionary(root,"en","id").empty());
        const auto d=root/"Dictionaries/en_to_id.txt";
        std::filesystem::remove(d);
        std::filesystem::create_symlink(outside,d);
        refused=false;try{uft::save_dictionary(root,"en","id",dictionary);}catch(const std::runtime_error&){refused=true;}
        check(refused&&std::filesystem::file_size(outside)==4);
        refused=false;try{(void)uft::load_dictionary(root,"en","id");}catch(const std::runtime_error&){refused=true;}
        check(refused);
        std::filesystem::remove_all(path);return 0;
    }catch(...){std::filesystem::remove_all(path);return 1;}
}
