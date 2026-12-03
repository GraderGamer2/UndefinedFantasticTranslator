#pragma once
#include "settings.hpp"
#include <array>
#include <charconv>
#include <stdexcept>
namespace uft::settings_format {
inline void validate(const Settings& s){
    if(s.source>11||s.target>10||s.mode>2||s.threads<1||s.threads>16||s.quant>2||s.nmt_model>1)
        throw std::runtime_error("Settings value out of range.");
}
inline Settings parse(std::string_view data){
    constexpr std::array<std::string_view,8> keys{
        "version=","source=","target=","mode=","threads=","quant=","retain=","nmt_model="
    };
    std::array<unsigned,8> v{};
    auto take=[&](std::size_t i){
        const auto nl=data.find('\n');
        if(nl==std::string_view::npos||nl<keys[i].size()||!data.starts_with(keys[i]))
            throw std::runtime_error("Invalid settings format.");
        const auto value=data.substr(keys[i].size(),nl-keys[i].size());
        const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),v[i]);
        if(error!=std::errc{}||end!=value.data()+value.size())
            throw std::runtime_error("Invalid settings value.");
        data.remove_prefix(nl+1);
    };
    take(0);
    if(v[0]!=1&&v[0]!=2)throw std::runtime_error("Unsupported settings version.");
    for(std::size_t i=1;i<(v[0]==1?7u:8u);++i)take(i);
    if(!data.empty()||v[6]>1)throw std::runtime_error("Invalid settings content.");
    Settings s{v[1],v[2],v[3],v[4],v[5],v[6]!=0,v[7]};
    validate(s);return s;
}
inline std::string serialize(const Settings& s){
    validate(s);
    return "version=2\nsource="+std::to_string(s.source)+"\ntarget="+std::to_string(s.target)+
        "\nmode="+std::to_string(s.mode)+"\nthreads="+std::to_string(s.threads)+
        "\nquant="+std::to_string(s.quant)+"\nretain="+std::to_string(s.retain?1:0)+
        "\nnmt_model="+std::to_string(s.nmt_model)+"\n";
}
}
