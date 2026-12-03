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
}
