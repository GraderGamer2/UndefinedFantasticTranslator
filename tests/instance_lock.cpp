#include "instance_lock.hpp"
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <iostream>
namespace fs=std::filesystem;
using namespace uft;
int main(){
    char tmp[]="/tmp/uft-lock-test-XXXXXX";
    if(!::mkdtemp(tmp))return 1;
    ::umask(0077);
    const fs::path root(tmp),path=root/"instance.lock";
    auto require=[](bool ok){if(!ok)throw std::runtime_error("Instance lock regression");};
    try{
        {
            InstanceLock first(path);
            require(first.status()==LockStatus::acquired);
            InstanceLock second(path);
            require(second.status()==LockStatus::busy);
        }
        {InstanceLock again(path);require(again.status()==LockStatus::acquired);}
        fs::permissions(path,fs::perms::group_read,fs::perm_options::add);
        require(InstanceLock(path).status()==LockStatus::unsafe);
        fs::permissions(path,fs::perms::group_read,fs::perm_options::remove);
        fs::create_hard_link(path,root/"hard");
        require(InstanceLock(path).status()==LockStatus::unsafe);
        fs::remove(root/"hard");
        fs::create_symlink(path,root/"link");
        require(InstanceLock(root/"link").status()==LockStatus::unsafe);
        require(::mkfifo((root/"fifo").c_str(),0600)==0);
        require(InstanceLock(root/"fifo").status()==LockStatus::unsafe);
        require(InstanceLock(root/"missing"/"lock").status()==LockStatus::unavailable);
        fs::remove_all(root);return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';fs::remove_all(root);return 1;}
}
