#include "model_manager.hpp"
#include "model_catalog.hpp"
#include "http_range.hpp"
#include "asset_reader.hpp"
#include "search_pagination.hpp"
#include <chrono>
#include <curl/curl.h>
#include <glib.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <memory>
#include <stdexcept>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace uft {
namespace {
namespace fs = std::filesystem;
struct Cancelled {};
void check(std::stop_token s) { if(s.stop_requested()) throw Cancelled{}; }
Result fail(std::string s) { Result r; r.error = std::move(s); return r; }
Result ok(std::string s) { Result r; r.text = std::move(s); return r; }
Result cancelled() { Result r; r.cancelled = true; return r; }
template<class F> Result guarded(std::stop_token stop, F f) {
    try { check(stop); return f(); }
    catch(const Cancelled&) { return cancelled(); }
    catch(const std::exception& e) { return stop.stop_requested() ? cancelled() : fail(e.what()); }
}
struct Fd {
    int fd;
    explicit Fd(int f):fd(f){if(fd<0) throw std::runtime_error("Cannot safely open model storage.");}
    ~Fd(){::close(fd);}
    Fd(const Fd&)=delete;
    Fd& operator=(const Fd&)=delete;
};
void private_dir(const fs::path& p, bool create=false) {
    if(create && ::mkdir(p.c_str(),0700)!=0 && errno!=EEXIST) throw std::runtime_error("Cannot create model staging directory.");
    struct stat st{};
    if(::lstat(p.c_str(), &st)!=0 || !S_ISDIR(st.st_mode) || st.st_uid!=::geteuid() || (st.st_mode&0077))
        throw std::runtime_error("Model storage must be an owner-private directory, not a symlink.");
}
void private_regular(int fd) {
    struct stat st{};
    if(::fstat(fd,&st)!=0 || !S_ISREG(st.st_mode) || st.st_uid!=::geteuid() || st.st_nlink!=1 || (st.st_mode&0077))
        throw std::runtime_error("Unsafe model staging file.");
}
std::uintmax_t fd_size(int fd) {
    struct stat st{};
    if(::fstat(fd,&st)!=0 || st.st_size<0) throw std::runtime_error("Cannot read model size.");
    return static_cast<std::uintmax_t>(st.st_size);
}
struct Lock {
    Fd fd;
    explicit Lock(const fs::path& root):fd(::open((root/"Models/.manager.lock").c_str(), O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600)){
        private_regular(fd.fd);
        if(::flock(fd.fd,LOCK_EX|LOCK_NB)!=0) throw std::runtime_error("Another model management operation is running.");
    }
};
void verify_root(const fs::path& root) {
    for(const auto& p:{root,root/"Models",root/"Models/NMT",root/"Models/LLM"}) private_dir(p);
}
bool exists_entry(const fs::path& p) { return fs::symlink_status(p).type()!=fs::file_type::not_found; }
bool valid_hash(int fd,std::string_view expected,std::uintmax_t exact,std::uintmax_t cap,std::stop_token stop) {
    const auto size=fd_size(fd);
    if(size==0||size>cap||(exact&&size!=exact)) return false;
    if(::lseek(fd,0,SEEK_SET)<0) throw std::runtime_error("Cannot seek model file.");
    std::unique_ptr<GChecksum,decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256),g_checksum_free);
    if(!hash) throw std::runtime_error("Cannot initialize SHA-256.");
    std::array<guchar,128*1024> buf;
    std::uintmax_t read_bytes=0;
    for(;;) {
        check(stop);
        const auto n=::read(fd,buf.data(),buf.size());
        if(n==0) break;
        if(n<0){if(errno==EINTR)continue;throw std::runtime_error("Cannot read model file.");}
        if(static_cast<std::uintmax_t>(n)>size-read_bytes)return false;
        read_bytes+=static_cast<std::uintmax_t>(n);
        g_checksum_update(hash.get(),buf.data(),n);
    }
    return read_bytes==size&&fd_size(fd)==size&&expected==g_checksum_get_string(hash.get());
}
bool verify_file(const fs::path& p,std::string_view hash,std::uintmax_t size,std::uintmax_t cap,std::stop_token stop) {
    if(!size||size>cap)return false;
    std::unique_ptr<GChecksum,decltype(&g_checksum_free)> digest(g_checksum_new(G_CHECKSUM_SHA256),g_checksum_free);
    if(!digest)throw std::runtime_error("Cannot initialize SHA-256.");
    asset_reader::read_exact(p,size,[&]{check(stop);},[&](std::string_view bytes){
        g_checksum_update(digest.get(),reinterpret_cast<const guchar*>(bytes.data()),static_cast<gssize>(bytes.size()));
    });
    return hash==g_checksum_get_string(digest.get());
}
struct CurlGlobal {
    CurlGlobal(){if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)throw std::runtime_error("Cannot initialize HTTPS.");}
    ~CurlGlobal(){curl_global_cleanup();}
};
using Curl=std::unique_ptr<CURL,decltype(&curl_easy_cleanup)>;
template<class T> void option(CURL* c,CURLoption o,T v) {
    if(curl_easy_setopt(c,o,v)!=CURLE_OK)throw std::runtime_error("Cannot configure HTTPS.");
}
int stop_cb(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t) {
    return static_cast<std::stop_token*>(p)->stop_requested()?1:0;
}
Curl https(const std::string& url,std::stop_token& stop) {
    static CurlGlobal global; (void)global;
    Curl c(curl_easy_init(),curl_easy_cleanup);
    if(!c)throw std::runtime_error("Cannot initialize HTTPS.");
    option(c.get(),CURLOPT_URL,url.c_str());
    option(c.get(),CURLOPT_PROTOCOLS_STR,"https");
    option(c.get(),CURLOPT_REDIR_PROTOCOLS_STR,"https");
    option(c.get(),CURLOPT_FOLLOWLOCATION,1L);
    option(c.get(),CURLOPT_MAXREDIRS,5L);
    option(c.get(),CURLOPT_SSL_VERIFYPEER,1L);
    option(c.get(),CURLOPT_SSL_VERIFYHOST,2L);
    option(c.get(),CURLOPT_NETRC,static_cast<long>(CURL_NETRC_IGNORED));
    option(c.get(),CURLOPT_NOSIGNAL,1L);
    option(c.get(),CURLOPT_CONNECTTIMEOUT,15L);
    option(c.get(),CURLOPT_LOW_SPEED_LIMIT,1024L);
    option(c.get(),CURLOPT_LOW_SPEED_TIME,45L);
    option(c.get(),CURLOPT_FAILONERROR,1L);
    option(c.get(),CURLOPT_NOPROGRESS,0L);
    option(c.get(),CURLOPT_XFERINFOFUNCTION,&stop_cb);
    option(c.get(),CURLOPT_XFERINFODATA,&stop);
    option(c.get(),CURLOPT_USERAGENT,"UndefinedFantasticTranslation");
    return c;
}
void transfer(CURL* c,std::stop_token stop) {
    const auto code=curl_easy_perform(c);
    check(stop);
    if(code!=CURLE_OK)throw std::runtime_error(std::string("HTTPS operation failed: ")+curl_easy_strerror(code));
    long status=0;
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    if(status<200||status>=300)throw std::runtime_error("Unexpected HTTP response.");
}
struct Sink {
    int fd; std::uintmax_t written,cap; std::stop_token stop;
    const Progress* progress; int last=-1;
    bool overflow=false;
};
size_t write_file(char* data,size_t size,size_t count,void* ptr) noexcept {
    auto& s=*static_cast<Sink*>(ptr);
    if(s.stop.stop_requested())return 0;
    if(size&&count>SIZE_MAX/size){s.overflow=true;return 0;}
    const size_t n=size*count;
    if(s.written>s.cap||n>s.cap-s.written){s.overflow=true;return 0;}
    size_t pos=0;
    while(pos<n) {
        const auto k=::write(s.fd,data+pos,n-pos);
        if(k<0&&errno==EINTR)continue;
        if(k<=0)return 0;
        pos+=static_cast<size_t>(k); s.written+=static_cast<size_t>(k);
    }
    const int percent=static_cast<int>(100*s.written/s.cap);
    if(percent!=s.last) {
        s.last=percent;
        try{if(*s.progress)(*s.progress)(static_cast<double>(s.written)/s.cap);}catch(...){return 0;}
    }
    return n;
}
void download_file(const fs::path& p,const std::string& url,std::string_view hash,std::uintmax_t exact,std::uintmax_t cap,std::stop_token stop,const Progress& progress) {
    Fd fd(::open(p.c_str(),O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600));
    private_regular(fd.fd);
    auto offset=fd_size(fd.fd);
    if(offset>cap)throw std::runtime_error("Partial file exceeds size limit; remove the partial installation.");
    if(offset==exact && valid_hash(fd.fd,hash,exact,cap,stop)){
        if(::fsync(fd.fd)!=0)throw std::runtime_error("Cannot sync verified staging file.");
        if(progress)progress(1.0);
        return;
    }
    // Full-length corrupt files cannot be resumed; discard only this staging file's contents.
    if(offset==cap){if(::ftruncate(fd.fd,0)!=0)throw std::runtime_error("Cannot reset partial file.");offset=0;}
    if(fs::space(p.parent_path()).available < cap-offset)throw std::runtime_error("Not enough free disk space for this model asset.");
    if(::lseek(fd.fd,static_cast<off_t>(offset),SEEK_SET)<0)throw std::runtime_error("Cannot seek partial file.");
    auto c=https(url,stop);
    Sink sink{fd.fd,offset,cap,stop,&progress};
    option(c.get(),CURLOPT_WRITEFUNCTION,&write_file);
    option(c.get(),CURLOPT_WRITEDATA,&sink);
    // CURLOPT_MAXFILESIZE_LARGE can reject a redirect's own Content-Length
    // before following it (especially for tiny JSON assets). The final-body
    // write callback enforces the exact cumulative staging limit instead.
    // The callback never writes redirect/error payloads as a verified asset;
    // HTTP status/range, exact byte count and SHA-256 remain mandatory.
    if(offset)option(c.get(),CURLOPT_RESUME_FROM_LARGE,static_cast<curl_off_t>(offset));
    const auto code=curl_easy_perform(c.get());
    long status=0; curl_easy_getinfo(c.get(),CURLINFO_RESPONSE_CODE,&status);
    if(sink.overflow){
        if(::ftruncate(fd.fd,static_cast<off_t>(offset))!=0)
            throw std::runtime_error("Cannot roll back oversized response.");
        check(stop);
        throw std::runtime_error("Response exceeds registered asset size; original partial retained.");
    }
    // Inspect the final response, not a redirect or proxy response. libcurl
    // 7.83+ exposes the received headers of the last request.
    if(offset&&status==206){
        curl_header* range=nullptr;
        const auto got=curl_easy_header(c.get(),"Content-Range",0,CURLH_HEADER,-1,&range);
        if(got!=CURLHE_OK||!range||range->amount!=1||!range->value||
           !http::matches_suffix(range->value,offset,exact)){
            if(::ftruncate(fd.fd,static_cast<off_t>(offset))!=0)
                throw std::runtime_error("Cannot roll back invalid resumed response.");
            check(stop);
            throw std::runtime_error("Invalid Content-Range; original partial retained.");
        }
    }else if(sink.written>offset&&status!=(offset?206:200)){
        if(::ftruncate(fd.fd,static_cast<off_t>(offset))!=0)
            throw std::runtime_error("Cannot roll back unexpected download response.");
    }
    check(stop);
    if(offset && (status==200||status==416||code==CURLE_RANGE_ERROR)) {
        if(::ftruncate(fd.fd,0)!=0)throw std::runtime_error("Cannot reset rejected resume.");
        throw std::runtime_error("Server rejected resume. Partial file reset; click Download again.");
    }
    if(code!=CURLE_OK)throw std::runtime_error(std::string("Download interrupted; partial kept: ")+curl_easy_strerror(code)+" (HTTP "+std::to_string(status)+").");
    if(status!=(offset?206:200))throw std::runtime_error("Unexpected download response.");
    if(!valid_hash(fd.fd,hash,exact,cap,stop)) {
        if(::ftruncate(fd.fd,0)!=0)throw std::runtime_error("Cannot reset corrupt download.");
        throw std::runtime_error("Model checksum or size mismatch; download rejected.");
    }
    if(::fsync(fd.fd)!=0)throw std::runtime_error("Cannot sync verified model file.");
}
void publish(const fs::path& from,const fs::path& to) {
    // Linux renameat2 is atomic and refuses to replace an existing installation.
    if(::syscall(SYS_renameat2,AT_FDCWD,from.c_str(),AT_FDCWD,to.c_str(),1U)!=0)
        throw std::runtime_error("Cannot publish verified model without replacing an existing entry.");
}
std::string url(std::string_view repo,std::string_view rev,std::string_view name) {
    return "https://huggingface.co/"+std::string(repo)+"/resolve/"+std::string(rev)+"/"+std::string(name);
}
size_t write_json(char* data,size_t size,size_t count,void* ptr) noexcept {
    auto& s=*static_cast<std::string*>(ptr);
    if(size&&count>SIZE_MAX/size)return 0;
    const auto n=size*count;
    if(n>2*1024*1024-s.size())return 0;
    try{s.append(data,n);return n;}catch(...){return 0;}
}
fs::path partial_path(const fs::path& dest,size_t index){
    if(catalog::directory_model(index))return dest.parent_path()/(index==0?".uft-nllb-partial":".uft-marian-partial");
    return dest.parent_path()/("."+std::string(hymt::models[index-1].filename)+".partial");
}
// Size-only accounting: never call an incomplete package verified.
std::pair<std::uintmax_t,std::uintmax_t> partial_bytes(const fs::path& root,size_t index,std::stop_token stop){
    const auto dest=catalog::installed(root,index),stage=partial_path(dest,index);
    std::uintmax_t received=0,total=0;
    auto size=[&](const fs::path& path,std::uintmax_t limit){
        check(stop);
        if(!exists_entry(path))return std::uintmax_t{0};
        Fd fd(::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
        private_regular(fd.fd);
        const auto n=fd_size(fd.fd);
        if(n>limit)throw std::runtime_error("Partial asset exceeds its registered size; remove the partial installation.");
        return n;
    };
    if(catalog::directory_model(index)){
        const auto assets=catalog::directory_assets(index);
        if(exists_entry(stage)){
            private_dir(stage);
            for(const auto& item:fs::directory_iterator(stage)){
                check(stop);
                if(std::none_of(assets.begin(),assets.end(),[&](const auto& a){return item.path().filename()==a.name;}))
                    throw std::runtime_error("Unexpected partial model entry; remove or inspect it manually.");
            }
        }
        for(const auto& a:assets){total+=a.size;received+=size(stage/a.name,a.size);}
    }else{
        const auto& a=hymt::models[index-1];
        total=a.size;received=size(stage,total);
    }
    return {received,total};
}
bool verify_install(const fs::path& root,size_t index,std::stop_token stop) {
    const auto dest=catalog::installed(root,index);
    if(catalog::directory_model(index)) {
        const auto assets=catalog::directory_assets(index);
        if(!fs::is_directory(fs::symlink_status(dest)))return false;
        for(const auto& item:fs::directory_iterator(dest))
            if(std::none_of(assets.begin(),assets.end(),[&](const auto& a){return item.path().filename()==a.name;}))return false;
        for(const auto& a:assets)
            if(!verify_file(dest/a.name,a.sha,a.size,a.size,stop))return false;
        return true;
    }
    const auto& asset=hymt::models[index-1];
    return verify_file(dest,asset.sha256,asset.size,asset.size,stop);
}
}
Result ModelManager::search(std::string query,std::stop_token stop) const {
    return guarded(stop,[&]{
        if(query.empty()||query.size()>128||query.find_first_not_of(" \t\r\n")==std::string::npos||
           !g_utf8_validate(query.data(),static_cast<gssize>(query.size()),nullptr))
            return fail("Enter a valid search term (1–128 UTF-8 bytes).");
        auto c=https("https://huggingface.co/api/models",stop);
        std::unique_ptr<char,decltype(&curl_free)> escaped(curl_easy_escape(c.get(),query.c_str(),static_cast<int>(query.size())),curl_free);
        if(!escaped)throw std::runtime_error("Cannot encode search term.");
        std::string endpoint=std::string(search_pagination::endpoint)+"limit=100&search="+escaped.get();
        option(c.get(),CURLOPT_FOLLOWLOCATION,0L);
        std::string json;
        option(c.get(),CURLOPT_WRITEFUNCTION,&write_json);
        option(c.get(),CURLOPT_WRITEDATA,&json);
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        std::array<std::string,search_pagination::max_pages> visited;
        bool nllb=false,hy=false,marian=false,complete=false;
        unsigned pages=0;
        std::string reason;
        for(unsigned i=0;i<search_pagination::max_pages;++i){
            check(stop);
            const auto left=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-std::chrono::steady_clock::now()).count();
            if(left<=0){reason="overall time budget reached";break;}
            if(std::find(visited.begin(),visited.begin()+i,endpoint)!=visited.begin()+i){
                reason="repeated pagination URL";break;
            }
            visited[i]=endpoint;
            option(c.get(),CURLOPT_URL,endpoint.c_str());
            option(c.get(),CURLOPT_TIMEOUT_MS,static_cast<long>(left));
            json.clear();
            try{transfer(c.get(),stop);}
            catch(const Cancelled&){throw;}
            catch(const std::exception&){
                if(!pages)throw;
                reason="later page request failed";break;
            }
            const auto parsed=nlohmann::json::parse(json,nullptr,false);
            if(!parsed.is_array()||parsed.size()>100){
                if(!pages)return fail("Invalid or oversized Hugging Face search response.");
                reason="invalid later page";break;
            }
            ++pages;
            for(const auto& item:parsed){
                check(stop);
                if(!item.is_object()||!item.contains("id")||!item["id"].is_string())continue;
                const auto& id=item["id"].get_ref<const std::string&>();
                nllb|=id==catalog::nllb_repo;hy|=id==catalog::hymt_repo;marian|=id==catalog::marian_repo;
            }
            if(nllb&&hy&&marian){complete=true;break;} // entire registered repository set found
            struct curl_header* header=nullptr;
            const auto code=curl_easy_header(c.get(),"Link",0,CURLH_HEADER,-1,&header);
            if(code==CURLHE_MISSING){complete=true;break;}
            if(code!=CURLHE_OK||!header||!header->value||header->amount!=1){
                reason="unsupported pagination header";break;
            }
            const auto link=search_pagination::parse(header->value);
            if(link.state==search_pagination::State::end){complete=true;break;}
            if(link.state!=search_pagination::State::next){reason="unsafe or unsupported pagination link";break;}
            endpoint=std::string(link.url);
        }
        check(stop);
        std::string text="Registered repository matches ("+std::to_string(pages)+" page(s)): ";
        if(nllb)text+="NLLB-200 INT8. ";
        if(hy)text+="HY-MT1.5 Q4/Q6/Q8. ";
        if(marian)text+="OPUS-MT English to Indonesian INT8 (experimental). ";
        if(!nllb&&!hy&&!marian)text+="None found. ";
        if(!complete)text+="Search incomplete: "+(reason.empty()?std::string("five-page cap reached"):reason)+". More matches may exist.";
        else text+="Only exact registered repositories are shown.";
        return ok(std::move(text));
    });
}
Result ModelManager::inspect(size_t index,std::stop_token stop) const {
    return guarded(stop,[&]{
        if(!catalog::valid(index))return fail("Invalid model selection.");
        verify_root(root_);
        Lock lock(root_);
        if(!exists_entry(catalog::installed(root_,index))){
            const auto [received,total]=partial_bytes(root_,index,stop);
            if(received)return ok("Not installed. Partial download: "+std::to_string(received)+" / "+std::to_string(total)+
                " bytes present (unverified). Download / resume to verify and install.");
            return ok("Not installed. Download to install or resume.");
        }
        if(!verify_install(root_,index,stop))return fail("Installed entry does not match registered model.");
        return ok("Installed and SHA-256 verified.");
    });
}
Result ModelManager::download(size_t index,bool accepted,std::stop_token stop,const Progress& progress) const {
    return guarded(stop,[&]{
        if(!catalog::valid(index)||!accepted)return fail("Select a model and explicitly accept its license and usage restrictions.");
        verify_root(root_);
        Lock lock(root_);
        const auto dest=catalog::installed(root_,index);
        if(exists_entry(dest)) {
            if(verify_install(root_,index,stop))return ok("Already installed and verified.");
            return fail("Existing model entry is invalid; remove it before downloading.");
        }
        // Validate every existing partial asset before contacting the network.
        // Do not begin a large transfer only to discover a later unsafe file.
        const auto [received,total]=partial_bytes(root_,index,stop);
        if(fs::space(dest.parent_path()).available<total-received)
            return fail("Not enough free disk space for the remaining model package.");
        Fd parent(::open(dest.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
        auto result=ok("Model installed and verified. Select the corresponding translation mode.");
        auto uncertain=ok("Model installed and verified, but directory sync failed; crash durability is uncertain.");
        if(catalog::directory_model(index)) {
            const auto assets=catalog::directory_assets(index);
            const auto repo=index==0?catalog::nllb_repo:catalog::marian_repo;
            const auto rev=index==0?catalog::nllb_rev:catalog::marian_rev;
            const auto stage=dest.parent_path()/(index==0?".uft-nllb-partial":".uft-marian-partial");
            private_dir(stage,true);
            for(const auto& item:fs::directory_iterator(stage))
                if(std::none_of(assets.begin(),assets.end(),[&](const auto& a){return item.path().filename()==a.name;}))
                    throw std::runtime_error("Unexpected file in staging directory.");
            std::uintmax_t total=0,done=0;
            for(const auto& a:assets)total+=a.size;
            for(const auto& a:assets) {
                check(stop);
                const Progress report=[&](double f){if(progress)progress((done+f*a.size)/total);};
                try{download_file(stage/a.name,url(repo,rev,a.name),a.sha,a.size,a.size,stop,report);}
                catch(const std::exception& e){throw std::runtime_error(std::string(a.name)+": "+e.what());}
                done+=a.size;
            }
            Fd staging(::open(stage.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
            if(::fsync(staging.fd)!=0)throw std::runtime_error("Cannot sync verified model directory.");
            check(stop); publish(stage,dest);
        } else {
            const auto& a=hymt::models[index-1];
            const auto stage=dest.parent_path()/("."+std::string(a.filename)+".partial");
            try{download_file(stage,url(catalog::hymt_repo,hymt::revision,a.filename),a.sha256,a.size,a.size,stop,progress);}
            catch(const std::exception& e){throw std::runtime_error(std::string(a.filename)+": "+e.what());}
            check(stop);publish(stage,dest);
        }
        // Publication is the commit point. A late stop or progress callback
        // must not misreport an installed model as cancelled/failed.
        const bool durable=::fsync(parent.fd)==0;
        try{if(progress)progress(1.0);}catch(...){}
        return durable?std::move(result):std::move(uncertain);
    });
}
Result ModelManager::import_gguf(size_t index,const fs::path& source,bool accepted,std::stop_token stop,const Progress& progress) const {
    return guarded(stop,[&]{
        if(!catalog::gguf(index)||!accepted)
            return fail("Select a registered GGUF variant and accept its model terms first.");
        verify_root(root_);Lock lock(root_);
        const auto dest=catalog::installed(root_,index);
        if(exists_entry(dest))return fail("Model entry already exists; remove it before importing.");
        if(!source.is_absolute())return fail("Select a local absolute file path.");
        const auto& asset=hymt::models[index-1];
        if(!fs::is_regular_file(fs::symlink_status(source))||fs::file_size(source)!=asset.size)
            return fail("Selected file does not match the registered GGUF size.");
        if(fs::space(dest.parent_path()).available<asset.size)return fail("Not enough disk space to import the model.");
        auto pattern=(dest.parent_path()/".uft-import.XXXXXX").string();
        Fd parent(::open(dest.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
        Fd output(::mkostemp(pattern.data(),O_CLOEXEC));
        struct Cleanup {const std::string& name;~Cleanup(){::unlink(name.c_str());}} cleanup{pattern};
        private_regular(output.fd);
        std::unique_ptr<GChecksum,decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256),g_checksum_free);
        if(!hash)throw std::runtime_error("Cannot initialize SHA-256.");
        std::uintmax_t done=0;
        int last=-1;
        asset_reader::read_exact(source,asset.size,[&]{check(stop);},[&](std::string_view bytes){
            g_checksum_update(hash.get(),reinterpret_cast<const guchar*>(bytes.data()),static_cast<gssize>(bytes.size()));
            for(std::size_t pos=0;pos<bytes.size();){
                check(stop);
                const auto n=::write(output.fd,bytes.data()+pos,bytes.size()-pos);
                if(n<0&&errno==EINTR)continue;
                if(n<=0)throw std::runtime_error("Cannot write import staging file.");
                pos+=static_cast<std::size_t>(n);
            }
            done+=bytes.size();
            const auto percent=static_cast<int>(100*done/asset.size);
            if(progress&&percent>last){last=percent;progress(static_cast<double>(done)/asset.size);}
        });
        if(asset.sha256!=g_checksum_get_string(hash.get()))
            return fail("Selected file failed the registered SHA-256 integrity check.");
        if(::fsync(output.fd)!=0)throw std::runtime_error("Cannot sync imported file.");
        auto result=ok("Local GGUF imported and verified. Original file was not changed.");
        auto uncertain=ok("Local GGUF installed and verified, but directory sync failed; crash durability is uncertain.");
        check(stop);publish(pattern,dest);
        if(::fsync(parent.fd)!=0)return uncertain;
        return result;
    });
}
Result ModelManager::import_directory(size_t index,const fs::path& source,bool accepted,std::stop_token stop,const Progress& progress) const {
    return guarded(stop,[&]{
        if(!catalog::directory_model(index)||!accepted)
            return fail("Select a registered NMT model and accept its terms first.");
        verify_root(root_);Lock lock(root_);
        const auto dest=catalog::installed(root_,index);
        if(exists_entry(dest))return fail("Model entry already exists; remove it before importing.");
        if(!source.is_absolute()||!fs::is_directory(fs::symlink_status(source)))
            return fail("Select a local regular directory, not a symbolic link.");
        const auto assets=catalog::directory_assets(index);
        // Validate the complete known-file set before allocating staging space.
        for(const auto& entry:fs::directory_iterator(source)){
            check(stop);
            if(!fs::is_regular_file(entry.symlink_status())||
               std::none_of(assets.begin(),assets.end(),[&](const auto& a){return entry.path().filename()==a.name;}))
                return fail("Unexpected entry in source folder; select the exact registered model package.");
        }
        std::uintmax_t total=0,done=0;
        for(const auto& a:assets){
            const auto path=source/a.name;
            if(!fs::is_regular_file(fs::symlink_status(path))||fs::file_size(path)!=a.size)
                return fail(std::string("Missing or invalid asset size: ")+a.name);
            total+=a.size;
        }
        if(fs::space(dest.parent_path()).available<total)return fail("Not enough disk space to import the model.");
        auto pattern=(dest.parent_path()/".uft-directory-import.XXXXXX").string();
        if(!::mkdtemp(pattern.data()))throw std::runtime_error("Cannot create private import staging directory.");
        // Remove only our known staged files, never recurse into the source.
        struct Cleanup {
            const std::string& path;
            std::span<const catalog::Asset> assets;
            bool published=false;
            ~Cleanup() noexcept {
                if(published)return;
                try{
                    std::error_code ec;
                    for(const auto& a:assets)fs::remove(fs::path(path)/a.name,ec);
                    fs::remove(path,ec);
                }catch(...){}
            }
        } cleanup{pattern,assets};
        const fs::path stage(pattern);
        Fd parent(::open(dest.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
        Fd staging(::open(stage.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
        int last=-1;
        for(const auto& a:assets){
            check(stop);
            Fd output(::openat(staging.fd,a.name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600));
            private_regular(output.fd);
            std::unique_ptr<GChecksum,decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256),g_checksum_free);
            if(!hash)throw std::runtime_error("Cannot initialize SHA-256.");
            asset_reader::read_exact(source/a.name,a.size,[&]{check(stop);},[&](std::string_view bytes){
                g_checksum_update(hash.get(),reinterpret_cast<const guchar*>(bytes.data()),static_cast<gssize>(bytes.size()));
                for(std::size_t pos=0;pos<bytes.size();){
                    check(stop);
                    const auto n=::write(output.fd,bytes.data()+pos,bytes.size()-pos);
                    if(n<0&&errno==EINTR)continue;
                    if(n<=0)throw std::runtime_error("Cannot write staged model asset.");
                    pos+=static_cast<std::size_t>(n);
                }
                done+=bytes.size();
                const auto percent=static_cast<int>(100*done/total);
                if(progress&&percent>last){last=percent;progress(static_cast<double>(done)/total);}
            });
            if(std::string_view(g_checksum_get_string(hash.get()))!=a.sha)
                return fail(std::string("Local asset failed registered SHA-256: ")+a.name);
            if(::fsync(output.fd)!=0)throw std::runtime_error("Cannot sync staged model asset.");
        }
        if(::fsync(staging.fd)!=0)throw std::runtime_error("Cannot sync staged model directory.");
        check(stop);
        // Prepare the successful outcome before crossing the commit point.
        auto result=ok("Local NMT package imported and verified. Original folder was not changed.");
        auto uncertain=ok("Local NMT package installed and verified, but directory sync failed; crash durability is uncertain.");
        publish(stage,dest);
        cleanup.published=true;
        if(::fsync(parent.fd)!=0)return uncertain;
        return result;
    });
}
Result ModelManager::remove(size_t index,std::stop_token stop) const {
    return guarded(stop,[&]{
        if(!catalog::valid(index))return fail("Invalid model selection.");
        verify_root(root_); Lock lock(root_);
        const auto dest=catalog::installed(root_,index);
        const auto partial=partial_path(dest,index);
        const auto assets=catalog::directory_assets(index);
        // Validate both entries before deleting anything. Never recursively
        // delete or follow symlinks. Same-user concurrent replacement is
        // outside this storage trust boundary.
        const auto validate_dir=[&](const fs::path& dir){
            if(!exists_entry(dir))return;
            private_dir(dir);
            for(const auto& item:fs::directory_iterator(dir)){
                check(stop);
                if(std::none_of(assets.begin(),assets.end(),[&](const auto& a){return item.path().filename()==a.name;})||
                   !fs::is_regular_file(item.symlink_status()))
                    throw std::runtime_error("Unexpected model entry; nothing removed.");
            }
        };
        const auto validate_file=[](const fs::path& p){
            if(exists_entry(p)&&!fs::is_regular_file(fs::symlink_status(p)))
                throw std::runtime_error("Unsafe model entry; nothing removed.");
        };
        if(catalog::directory_model(index)){validate_dir(dest);validate_dir(partial);}
        else{validate_file(dest);validate_file(partial);}
        auto success=ok("Selected model and its partial download removed.");
        auto uncertain=fail("Removal may be incomplete; verify the selected model and retry removal.");
        check(stop);
        // Once deletion begins, do not return cancellation for a partially
        // committed filesystem change. Preflight reduces avoidable partial
        // deletion, but individual unlink operations are not transactional.
        try{
            for(const auto& path:{dest,partial}){
                if(!exists_entry(path))continue;
                if(catalog::directory_model(index)){
                    for(const auto& a:assets)fs::remove(path/a.name);
                }
                fs::remove(path);
            }
        }catch(...){return uncertain;}
        return success;
    });
}
}
