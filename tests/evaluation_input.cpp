#include "evaluation_input.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
namespace fs=std::filesystem;
using uft::evaluation_input::lines;
int main(){
    char tmp[]="/tmp/uft-evaluation-input-XXXXXX";
    if(!::mkdtemp(tmp))return 1;
    const fs::path root(tmp),p=root/"input";
    auto check=[](bool v){if(!v)throw std::runtime_error("Evaluation input regression");};
    auto write=[&](const std::string& s){std::ofstream(p,std::ios::binary|std::ios::trunc)<<s;};
    auto rejects=[&](const fs::path& path){
        try{(void)lines(path);}catch(const std::runtime_error&){return true;}return false;
    };
    try{
        write("first\r\n\nlast\r");check(lines(p)==std::vector<std::string>{"first","","last"});
        write("first\n");check(lines(p)==std::vector<std::string>{"first"});
        write("\n");check(lines(p)==std::vector<std::string>{""});
        write("日本語\nالعربية");check(lines(p)==std::vector<std::string>{"日本語","العربية"});
        // CRLF and an ordinary row across the 128 KiB read boundary.
        std::string big(128*1024-1,'x');write(big+"\r\nsecond");
        check(lines(p)==std::vector<std::string>{big,"second"});
        write(std::string(128*1024+1,'x'));check(rejects(p));
        write(std::string(10001,'\n'));check(rejects(p));
        write(std::string(10000,'\n'));check(lines(p).size()==10000);
        write("");check(rejects(p));
        fs::resize_file(p,8*1024*1024+1);check(rejects(p));
        fs::create_symlink(p,root/"link");check(rejects(root/"link"));
        check(::mkfifo((root/"fifo").c_str(),0600)==0);check(rejects(root/"fifo"));
        check(rejects(root)&&rejects(root/"absent"));
        fs::remove_all(root);return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';fs::remove_all(root);return 1;}
}
