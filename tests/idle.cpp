#include "core.hpp"
#include <chrono>
#include <iostream>
#include <thread>
#include <sys/resource.h>
int main(){
    using namespace std::chrono;
    uft::Controller c;
    uft::Worker worker(c);
    // Let worker startup complete. The diagnostic measures the whole test
    // process, not the desktop, GPU or a model backend.
    std::this_thread::sleep_for(milliseconds(25));
    struct rusage before{},after{};
    if(::getrusage(RUSAGE_SELF,&before)!=0)return 1;
    const auto start=steady_clock::now();
    std::this_thread::sleep_for(milliseconds(500));
    if(::getrusage(RUSAGE_SELF,&after)!=0)return 1;
    const auto us=[](const timeval& t){return 1000000LL*t.tv_sec+t.tv_usec;};
    const auto cpu=us(after.ru_utime)+us(after.ru_stime)-us(before.ru_utime)-us(before.ru_stime);
    const auto wall=duration_cast<microseconds>(steady_clock::now()-start).count();
    std::cout<<"worker_idle_wall_us="<<wall<<"\nworker_idle_cpu_us="<<cpu<<'\n';
    // Broad guard against a busy loop, not a hardware power assertion.
    return cpu<100000?0:1;
}
