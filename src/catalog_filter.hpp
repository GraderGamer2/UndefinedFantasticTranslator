#pragma once
#include "model_catalog.hpp"
#include <array>
#include <string_view>

namespace uft::catalog {
enum class Family { all, nmt, llm };
inline constexpr std::size_t no_model=labels.size();
inline constexpr std::array<std::string_view,11> nllb_languages{
    "en","id","ja","de","nb","nn","zh-Hans","ko","ar","fr","es"
};
inline bool nllb_language(std::string_view language){
    for(auto code:nllb_languages)if(language==code)return true;
    return false;
}
// Auto denotes a possible source, not a confirmed supported pair.
inline bool supports_pair(std::size_t index,std::string_view source,std::string_view target){
    if(!valid(index)||source.empty()||target.empty()||source==target||target=="auto")return false;
    if(index==marian_index)return (source=="en"||source=="auto")&&target=="id";
    if(index==0)return (source=="auto"||nllb_language(source))&&nllb_language(target);
    return (source=="auto"||hymt::language(source))&&hymt::language(target);
}
inline std::string_view repository(std::size_t index){
    if(index==0)return nllb_repo;
    if(index==marian_index)return marian_repo;
    if(gguf(index))return hymt_repo;
    return {};
}
inline char lower_ascii(char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;}
inline bool contains_ascii(std::string_view hay,std::string_view needle){
    if(needle.empty())return true;
    if(needle.size()>hay.size())return false;
    for(std::size_t i=0;i<=hay.size()-needle.size();++i){
        std::size_t j=0;
        while(j<needle.size()&&lower_ascii(hay[i+j])==lower_ascii(needle[j]))++j;
        if(j==needle.size())return true;
    }
    return false;
}
inline bool matches_query(std::size_t index,std::string_view query){
    if(!valid(index)||query.size()>512)return false;
    constexpr std::string_view spaces=" \t\r\n";
    while(!query.empty()){
        const auto first=query.find_first_not_of(spaces);
        if(first==std::string_view::npos)return true;
        query.remove_prefix(first);
        const auto end=query.find_first_of(spaces);
        const auto word=query.substr(0,end);
        if(!contains_ascii(labels[index],word)&&!contains_ascii(repository(index),word))return false;
        if(end==std::string_view::npos)return true;
        query.remove_prefix(end);
    }
    return true;
}
struct VisibleModels {
    std::array<std::size_t,labels.size()> indices{};
    std::size_t count=0;
    std::size_t at(std::size_t position)const noexcept{return position<count?indices[position]:no_model;}
    std::size_t position(std::size_t index)const noexcept{
        for(std::size_t i=0;i<count;++i)if(indices[i]==index)return i;
        return no_model;
    }
};
inline VisibleModels matching(Family family,bool pair_only,std::string_view source,
                              std::string_view target,std::string_view query={}){
    VisibleModels out;
    for(std::size_t i=0;i<labels.size();++i){
        if(family!=Family::all&&!(family==Family::nmt&&directory_model(i))&&
           !(family==Family::llm&&gguf(i)))continue;
        if(pair_only&&!supports_pair(i,source,target))continue;
        if(!matches_query(i,query))continue;
        out.indices[out.count++]=i;
    }
    return out;
}
}
