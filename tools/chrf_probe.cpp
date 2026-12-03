// Development-only synthetic metric probe. Never installed with the app.
#include "evaluation.hpp"
#include <iomanip>
#include <iostream>
#include <string_view>
int main(int argc,char** argv){
    if(argc<3||argc>129||argc%2==0)return 2;
    try{
        uft::evaluation::Chrf metric;
        for(int i=1;i<argc;i+=2){
            const std::string_view h(argv[i]),r(argv[i+1]);
            if(h.size()>4096||r.size()>4096)return 2;
            metric.add(h,r);
        }
        std::cout<<std::setprecision(17)<<metric.score()<<'\n';
        return 0;
    }catch(...){return 1;}
}
