#pragma once
#include <cstddef>
#include <string_view>

namespace uft::segmentation {
// Preserve explicit line boundaries byte-for-byte. Input is validated UTF-8;
// CRLF is one boundary, and NEL, LS and PS are recognized without decoding
// or allocating the entire string. No implicit Unicode wrapping is performed.
struct LineSpan { std::size_t end, next; };
inline LineSpan line_span(std::string_view source,std::size_t pos) noexcept {
    for(auto i=pos;i<source.size();++i){
        const auto c=static_cast<unsigned char>(source[i]);
        if(c=='\n')return {i,i+1};
        if(c=='\r')return {i,i+1+(i+1<source.size()&&source[i+1]=='\n')};
        if(c==0xc2&&source.size()-i>=2&&static_cast<unsigned char>(source[i+1])==0x85)
            return {i,i+2};
        if(c==0xe2&&source.size()-i>=3&&static_cast<unsigned char>(source[i+1])==0x80){
            const auto last=static_cast<unsigned char>(source[i+2]);
            if(last==0xa8||last==0xa9)return {i,i+3};
        }
    }
    return {source.size(),source.size()};
}
// Unicode General_Category=Zs (space separators) plus ASCII horizontal tab.
// Do not trim internal spaces, format controls, or vertical whitespace.
inline std::size_t horizontal_space_width(std::string_view s) noexcept {
    if(s.empty())return 0;
    if(s.front()==' '||s.front()=='\t')return 1;
    if(s.starts_with("\u00a0"))return 2;
    if(s.starts_with("\u1680")||s.starts_with("\u202f")||s.starts_with("\u205f")||s.starts_with("\u3000"))return 3;
    if(s.size()>=3&&static_cast<unsigned char>(s[0])==0xe2&&static_cast<unsigned char>(s[1])==0x80){
        const auto last=static_cast<unsigned char>(s[2]);
        if(last>=0x80&&last<=0x8a)return 3;
    }
    return 0;
}
struct LineBody { std::size_t first, end; };
// Return half-open bounds of the body; a blank line has first == end.
// For valid UTF-8, backtracking over continuation bytes finds a full scalar.
inline LineBody line_body(std::string_view line) noexcept {
    std::size_t first=0,end=line.size();
    while(first<end){
        const auto width=horizontal_space_width(line.substr(first));
        if(!width)break;
        first+=width;
    }
    while(end>first){
        auto start=end-1;
        while(start>first&&(static_cast<unsigned char>(line[start])&0xc0)==0x80)--start;
        if(horizontal_space_width(line.substr(start,end-start))!=end-start)break;
        end=start;
    }
    return {first,end};
}
}
