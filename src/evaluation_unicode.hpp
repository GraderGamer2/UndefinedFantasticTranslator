#pragma once
#include <string>
#include <string_view>
#include <stdexcept>

namespace uft::evaluation::unicode {
inline bool whitespace(char32_t c) noexcept {
    // Python str.isspace(), as used by SacreBLEU.
    return (c>=9&&c<=13)||(c>=0x1c&&c<=0x20)||c==0x85||c==0xa0||c==0x1680||
           (c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000;
}
inline std::u32string scalars(std::string_view s,bool remove_whitespace=true) {
    if(s.size()>128*1024)throw std::invalid_argument("Evaluation segment exceeds 128 KiB.");
    std::u32string out;
    out.reserve(s.size());
    for(std::size_t i=0;i<s.size();) {
        const auto b=static_cast<unsigned char>(s[i++]);
        char32_t cp=0,min=0;unsigned tail=0;
        if(b<0x80)cp=b;
        else if(b>=0xc2&&b<=0xdf){cp=b&0x1f;tail=1;min=0x80;}
        else if(b>=0xe0&&b<=0xef){cp=b&0xf;tail=2;min=0x800;}
        else if(b>=0xf0&&b<=0xf4){cp=b&7;tail=3;min=0x10000;}
        else throw std::invalid_argument("Invalid UTF-8 evaluation segment.");
        if(tail>s.size()-i)throw std::invalid_argument("Truncated UTF-8 evaluation segment.");
        for(unsigned k=0;k<tail;++k){const auto t=static_cast<unsigned char>(s[i++]);if((t&0xc0)!=0x80)throw std::invalid_argument("Invalid UTF-8 continuation.");cp=(cp<<6)|(t&0x3f);}
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp==0)throw std::invalid_argument("Invalid Unicode scalar in evaluation segment.");
        if(!remove_whitespace||!whitespace(cp))out.push_back(cp);
    }
    return out;
}
}
