#include "http_range.hpp"
#include <stdexcept>
int main(){
    using uft::http::matches_suffix;
    auto check=[](bool v){if(!v)throw std::runtime_error("HTTP Content-Range regression");};
    check(matches_suffix("bytes 20-99/100",20,100));
    check(matches_suffix(" \tbytes 20-99/100\t",20,100));
    check(!matches_suffix("bytes 21-99/100",20,100));
    check(!matches_suffix("bytes 20-98/100",20,100));
    check(!matches_suffix("bytes 20-99/101",20,100));
    check(!matches_suffix("bytes 20-99/*",20,100));
    check(!matches_suffix("bytes 20-99/100, bytes 20-99/100",20,100));
    check(!matches_suffix("bytes 18446744073709551616-99/100",20,100));
    check(!matches_suffix("bytes +20-99/100",20,100));
    check(!matches_suffix("bytes 0-99/100",0,100));
    check(!matches_suffix("bytes 100-99/100",100,100));
}
