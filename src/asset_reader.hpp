#pragma once
#include <array>
#include <cerrno>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string_view>
#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace uft::asset_reader {
namespace detail {
struct Fd {
    int value;
    ~Fd(){if(value>=0)::close(value);}
    Fd(const Fd&)=delete;
    Fd& operator=(const Fd&)=delete;
    explicit Fd(int fd):value(fd){}
};
inline bool same(const struct stat& a,const struct stat& b) noexcept {
    return a.st_dev==b.st_dev&&a.st_ino==b.st_ino&&a.st_size==b.st_size&&
        a.st_mtim.tv_sec==b.st_mtim.tv_sec&&a.st_mtim.tv_nsec==b.st_mtim.tv_nsec&&
        a.st_ctim.tv_sec==b.st_ctim.tv_sec&&a.st_ctim.tv_nsec==b.st_ctim.tv_nsec;
}
}
// Reads at most the registered length plus one EOF probe byte. Consumers
// receive borrowed chunks. Cancellation may throw from check(); no digest
// is accepted unless the complete read and metadata checks succeed.
template<class Check,class Consume>
void read_exact(const std::filesystem::path& path,std::uintmax_t exact,Check check,Consume consume){
    check();
    detail::Fd fd(::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
    struct stat before{};
    if(fd.value<0||::fstat(fd.value,&before)!=0||!S_ISREG(before.st_mode)||
       before.st_size<0||static_cast<std::uintmax_t>(before.st_size)!=exact)
        throw std::runtime_error("Missing asset or invalid registered asset size/type.");
    std::array<char,128*1024> buffer{};
    auto read=[&](std::size_t n){
        for(;;){
            check();
            const auto got=::read(fd.value,buffer.data(),n);
            if(got<0&&errno==EINTR)continue;
            if(got<0)throw std::runtime_error("Cannot read registered asset.");
            return static_cast<std::size_t>(got);
        }
    };
    auto left=exact;
    while(left){
        const auto n=read(static_cast<std::size_t>(std::min<std::uintmax_t>(left,buffer.size())));
        if(!n)throw std::runtime_error("Registered asset ended early.");
        consume(std::string_view(buffer.data(),n));
        left-=n;
    }
    if(read(1)!=0)throw std::runtime_error("Registered asset grew during verification.");
    struct stat after{},entry{};
    if(::fstat(fd.value,&after)!=0||::lstat(path.c_str(),&entry)!=0||
       !S_ISREG(entry.st_mode)||!detail::same(before,after)||!detail::same(after,entry))
        throw std::runtime_error("Registered asset changed during verification.");
    check();
}
}
