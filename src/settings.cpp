#include "settings.hpp"
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <cstdio>
#include <fcntl.h>
#include <stdexcept>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
namespace uft {
namespace {
struct Fd {
    int fd;
    explicit Fd(int f):fd(f){if(fd<0)throw std::runtime_error("Cannot open settings.");}
    ~Fd(){::close(fd);}
    Fd(const Fd&)=delete;
};
void check_dir(const std::filesystem::path& p) {
    struct stat st{};
    if(::lstat(p.c_str(),&st)!=0||!S_ISDIR(st.st_mode)||st.st_uid!=::geteuid()||(st.st_mode&0077))
        throw std::runtime_error("Unsafe settings directory.");
}
void check_file(int fd){
    struct stat st{};
    if(::fstat(fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_uid!=::geteuid()||
       st.st_nlink!=1||(st.st_mode&0077))throw std::runtime_error("Unsafe settings file.");
}
void validate(const Settings& s){
    if(s.source>11||s.target>10||s.mode>2||s.threads<1||s.threads>16||s.quant>2)
        throw std::runtime_error("Settings value out of range.");
}
std::filesystem::path directory(const std::filesystem::path& root){
    check_dir(root);auto dir=root/"Config";check_dir(dir);return dir;
}
Settings parse(std::string_view data){
    constexpr std::array<std::string_view,7> keys{"version=","source=","target=","mode=","threads=","quant=","retain="};
    std::array<unsigned,7> values{};
    for(std::size_t i=0;i<keys.size();++i){
        const auto newline=data.find('\n');
        if(newline==std::string_view::npos||!data.starts_with(keys[i]))
            throw std::runtime_error("Invalid settings format.");
        const auto val=data.substr(keys[i].size(),newline-keys[i].size());
        const auto [end,err]=std::from_chars(val.data(),val.data()+val.size(),values[i]);
        if(err!=std::errc{}||end!=val.data()+val.size())throw std::runtime_error("Invalid settings value.");
        data.remove_prefix(newline+1);
    }
    if(!data.empty()||values[0]!=1||values[6]>1)throw std::runtime_error("Unsupported settings version or content.");
    Settings s{values[1],values[2],values[3],values[4],values[5],values[6]!=0};
    validate(s);return s;
}
}
Settings load_settings(const std::filesystem::path& root){
    const auto path=directory(root)/"preferences-v1";
    int raw=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(raw<0&&errno==ENOENT)return {};
    Fd file(raw);check_file(file.fd);
    std::string data;
    std::array<char,256> buf{};
    for(;;){
        auto n=::read(file.fd,buf.data(),buf.size());
        if(n<0&&errno==EINTR)continue;
        if(n<0)throw std::runtime_error("Cannot read settings.");
        if(!n)break;
        if(data.size()+static_cast<std::size_t>(n)>1024)throw std::runtime_error("Settings file too large.");
        data.append(buf.data(),static_cast<std::size_t>(n));
    }
    return parse(data);
}
void save_settings(const std::filesystem::path& root,const Settings& s){
    validate(s);
    const auto dir=directory(root),path=dir/"preferences-v1";
    // Refuse unsafe existing files rather than following or overwriting links.
    int existing=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(existing>=0){Fd file(existing);check_file(file.fd);}
    else if(errno!=ENOENT)throw std::runtime_error("Cannot replace unsafe settings.");
    auto pattern=(dir/".preferences.XXXXXX").string();
    Fd temp(::mkstemp(pattern.data()));
    struct Cleanup{const std::string& path;~Cleanup(){::unlink(path.c_str());}} cleanup{pattern};
    const auto data="version=1\nsource="+std::to_string(s.source)+"\ntarget="+std::to_string(s.target)+
        "\nmode="+std::to_string(s.mode)+"\nthreads="+std::to_string(s.threads)+
        "\nquant="+std::to_string(s.quant)+"\nretain="+std::to_string(s.retain?1:0)+"\n";
    for(std::size_t pos=0;pos<data.size();){
        auto n=::write(temp.fd,data.data()+pos,data.size()-pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)throw std::runtime_error("Cannot write settings.");
        pos+=static_cast<std::size_t>(n);
    }
    if(::fsync(temp.fd)!=0||::rename(pattern.c_str(),path.c_str())!=0)
        throw std::runtime_error("Cannot commit settings.");
    Fd dirfd(::open(dir.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
    if(::fsync(dirfd.fd)!=0)throw std::runtime_error("Settings saved but directory sync failed.");
}
}
