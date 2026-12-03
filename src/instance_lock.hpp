#pragma once
#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace uft {
enum class LockStatus { acquired, unsafe, busy, unavailable };
class InstanceLock {
    int fd_=-1;
    LockStatus status_=LockStatus::unavailable;
public:
    explicit InstanceLock(const std::filesystem::path& path) noexcept {
        fd_=::open(path.c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
        if(fd_<0){
            if(errno==ELOOP||errno==EISDIR)status_=LockStatus::unsafe;
            return;
        }
        struct stat st{};
        if(::fstat(fd_,&st)!=0){::close(fd_);fd_=-1;return;}
        if(!S_ISREG(st.st_mode)||st.st_uid!=::geteuid()||st.st_nlink!=1||(st.st_mode&0077)){
            status_=LockStatus::unsafe;::close(fd_);fd_=-1;return;
        }
        int result;
        do{result=::flock(fd_,LOCK_EX|LOCK_NB);}while(result!=0&&errno==EINTR);
        if(result!=0){
            status_=(errno==EWOULDBLOCK||errno==EAGAIN)?LockStatus::busy:LockStatus::unavailable;
            ::close(fd_);fd_=-1;return;
        }
        status_=LockStatus::acquired;
    }
    ~InstanceLock(){if(fd_>=0)::close(fd_);}
    InstanceLock(const InstanceLock&)=delete;
    InstanceLock& operator=(const InstanceLock&)=delete;
    LockStatus status() const noexcept{return status_;}
};
}
