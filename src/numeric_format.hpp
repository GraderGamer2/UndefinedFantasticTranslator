#pragma once
#include <algorithm>
#include <string>
#include <string_view>

namespace uft::numeric {
struct Format {char decimal,group;};
inline Format format(std::string_view lang,bool arabic_symbols=false){
    if(lang=="id"||lang=="de"||lang=="es")return {',','.'};
    if(lang=="fr"||lang=="nb"||lang=="nn")return {',','~'};
    if(lang=="ar"&&arabic_symbols)return {'D','G'};
    return {'.',','};
}
inline bool digit(char c){return c>='0'&&c<='9';}
inline bool known(std::string_view lang){
    return lang=="en"||lang=="id"||lang=="de"||lang=="es"||lang=="fr"||
           lang=="nb"||lang=="nn"||lang=="ar"||lang=="ja"||lang=="ko"||lang=="zh-Hans";
}
// Input contains normalized decimal digits, optional sign and percent;
// ~ denotes NBSP/NNBSP, D/G denote Arabic decimal/group separators.
// Optional E/e exponent is normalized lexically, not evaluated as a float.
// Only normalize strictly valid conventional three-digit grouping.
// Preserve precision and leading zeros, and treat other formats as opaque.
inline std::string canonical(std::string_view token,std::string_view lang){
    auto raw=[&]{return "raw:"+std::string(token);};
    if(token.empty()||!known(lang))return raw();
    const auto fmt=format(lang,token.find_first_of("DG")!=std::string_view::npos);
    std::string result="num:";
    auto body=token;
    if(body.front()=='+'||body.front()=='-'){result+=body.front();body.remove_prefix(1);}
    const bool percent=!body.empty()&&body.back()=='%';
    if(percent)body.remove_suffix(1);
    if(body.empty())return raw();
    std::string_view exponent;
    bool negative_exponent=false;
    const auto e=body.find_first_of("eE");
    if(e!=std::string_view::npos){
        exponent=body.substr(e+1);
        body=body.substr(0,e);
        if(!exponent.empty()&&(exponent.front()=='+'||exponent.front()=='-')){
            negative_exponent=exponent.front()=='-';exponent.remove_prefix(1);
        }
        if(exponent.empty()||!std::all_of(exponent.begin(),exponent.end(),digit))return raw();
    }
    const auto split=body.find(fmt.decimal);
    auto integer=body.substr(0,split);
    auto fractional=split==std::string_view::npos?std::string_view{}:body.substr(split+1);
    if(integer.empty()||(split!=std::string_view::npos&&fractional.empty()))return raw();
    bool grouped=integer.find(fmt.group)!=std::string_view::npos;
    std::size_t group_size=0;
    bool first=true;
    for(char c:integer){
        if(digit(c)){result+=c;++group_size;continue;}
        if(c!=fmt.group||!group_size||
           (first?(group_size>3||integer.front()=='0'):group_size!=3))return raw();
        first=false;group_size=0;
    }
    if(!group_size||(grouped&&group_size!=3))return raw();
    if(split!=std::string_view::npos){
        result+='.';
        for(char c:fractional){if(!digit(c))return raw();result+=c;}
    }
    if(e!=std::string_view::npos){
        result+='e';
        if(negative_exponent)result+='-';
        result+=exponent;
    }
    if(percent)result+='%';
    return result;
}
}
