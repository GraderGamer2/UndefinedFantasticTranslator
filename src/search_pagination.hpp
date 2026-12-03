#pragma once
#include <string_view>

namespace uft::search_pagination {
inline constexpr std::string_view endpoint="https://huggingface.co/api/models?";
inline constexpr unsigned max_pages=5;
enum class State { end, next, invalid };
struct Link {State state=State::end;std::string_view url;};
inline std::string_view trim(std::string_view v){
    const auto first=v.find_first_not_of(" \t");
    if(first==std::string_view::npos)return {};
    return v.substr(first,v.find_last_not_of(" \t")-first+1);
}
inline bool safe_url(std::string_view url){
    if(url.size()<=endpoint.size()||url.size()>4096||!url.starts_with(endpoint))return false;
    // Only printable ASCII URL bytes. Reject fragments, backslashes and
    // whitespace instead of relying on a URL parser's normalization.
    for(unsigned char c:url)
        if(c<=32||c>=127||c=='#'||c=='\\'||c=='<'||c=='>'||c=='"')return false;
    return true;
}
// Deliberately narrow Hub Link grammar, not a general RFC 8288 parser.
// Accept a comma-separated list of <URL>; rel="next"/"prev"/"first"/"last".
// Unsupported syntax is reported as incomplete, never followed.
inline Link parse(std::string_view header){
    if(header.size()>8192)return {State::invalid,{}};
    header=trim(header);
    if(header.empty())return {State::invalid,{}};
    Link result;
    while(!header.empty()){
        if(header.front()!='<')return {State::invalid,{}};
        const auto end=header.find('>');
        if(end==std::string_view::npos)return {State::invalid,{}};
        const auto url=header.substr(1,end-1);
        header=trim(header.substr(end+1));
        if(header.empty()||header.front()!=';')return {State::invalid,{}};
        header=trim(header.substr(1));
        if(!header.starts_with("rel="))return {State::invalid,{}};
        header.remove_prefix(4);
        if(header.empty()||header.front()!='"')return {State::invalid,{}};
        header.remove_prefix(1);
        const auto quote=header.find('"');
        if(quote==std::string_view::npos)return {State::invalid,{}};
        const auto relation=header.substr(0,quote);
        if(relation=="next"){
            if(result.state==State::next||!safe_url(url))return {State::invalid,{}};
            result={State::next,url};
        }else if(relation!="prev"&&relation!="first"&&relation!="last")return {State::invalid,{}};
        header=trim(header.substr(quote+1));
        if(header.empty())break;
        if(header.front()!=',')return {State::invalid,{}};
        header=trim(header.substr(1));
        if(header.empty())return {State::invalid,{}};
    }
    return result;
}
}
