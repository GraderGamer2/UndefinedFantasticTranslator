#include "settings.hpp"
#include "quality.hpp"
#include <algorithm>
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
std::filesystem::path directory(const std::filesystem::path& root, const char* name="Config"){
    check_dir(root);auto dir=root/name;check_dir(dir);return dir;
}
std::filesystem::path dictionary_path(const std::filesystem::path& root,std::string_view source,std::string_view target){
    constexpr std::array<std::string_view,11> langs{"en","id","ja","de","nb","nn","zh-Hans","ko","ar","fr","es"};
    const auto valid=[&](std::string_view lang){return std::find(langs.begin(),langs.end(),lang)!=langs.end();};
    if(!valid(source)||!valid(target)||source==target)throw std::invalid_argument("Select two distinct explicit languages for the dictionary.");
    return directory(root,"Dictionaries")/(std::string(source)+"_to_"+std::string(target)+".txt");
}
std::string read_private(const std::filesystem::path& path,std::size_t limit){
    const int raw=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(raw<0&&errno==ENOENT)return {};
    Fd file(raw);check_file(file.fd);
    std::string data;
    std::array<char,1024> buf{};
    for(;;){
        const auto n=::read(file.fd,buf.data(),buf.size());
        if(n<0&&errno==EINTR)continue;
        if(n<0)throw std::runtime_error("Cannot read private file.");
        if(!n)break;
        if(data.size()+static_cast<std::size_t>(n)>limit)throw std::runtime_error("Private file exceeds size limit.");
        data.append(buf.data(),static_cast<std::size_t>(n));
    }
    return data;
}
void write_private(const std::filesystem::path& path,std::string_view data){
    const auto dir=path.parent_path();
    int existing=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(existing>=0){Fd file(existing);check_file(file.fd);}
    else if(errno!=ENOENT)throw std::runtime_error("Cannot replace unsafe private file.");
    auto pattern=(dir/".uft-save.XXXXXX").string();
    Fd temp(::mkstemp(pattern.data()));
    struct Cleanup{const std::string& path;~Cleanup(){::unlink(path.c_str());}} cleanup{pattern};
    for(std::size_t pos=0;pos<data.size();){
        const auto n=::write(temp.fd,data.data()+pos,data.size()-pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)throw std::runtime_error("Cannot write private file.");
        pos+=static_cast<std::size_t>(n);
    }
    if(::fsync(temp.fd)!=0||::rename(pattern.c_str(),path.c_str())!=0)
        throw std::runtime_error("Cannot commit private file.");
    Fd dirfd(::open(dir.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
    if(::fsync(dirfd.fd)!=0)throw std::runtime_error("File saved but directory sync failed.");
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
    // Distinguish a missing preferences file from an existing malformed empty one.
    if(std::filesystem::symlink_status(path).type()==std::filesystem::file_type::not_found)return {};
    return parse(read_private(path,1024));
}
void save_settings(const std::filesystem::path& root,const Settings& s){
    validate(s);
    const auto data="version=1\nsource="+std::to_string(s.source)+"\ntarget="+std::to_string(s.target)+
        "\nmode="+std::to_string(s.mode)+"\nthreads="+std::to_string(s.threads)+
        "\nquant="+std::to_string(s.quant)+"\nretain="+std::to_string(s.retain?1:0)+"\n";
    write_private(directory(root)/"preferences-v1",data);
}
std::string load_dictionary(const std::filesystem::path& root,std::string_view source,std::string_view target){
    auto text=read_private(dictionary_path(root,source,target),8192);
    (void)quality::parse_glossary(text);
    return text;
}
void save_dictionary(const std::filesystem::path& root,std::string_view source,std::string_view target,std::string_view text){
    (void)quality::parse_glossary(text);
    write_private(dictionary_path(root,source,target),text);
}
}
