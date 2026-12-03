#pragma once
#include <array>
#include <span>

namespace uft::prompt_guard {
template<class Token>
bool valid_markers(const std::array<Token,3>& markers,Token vocab_size) noexcept {
    for(auto id:markers)if(id<0||id>=vocab_size)return false;
    return markers[0]!=markers[1]&&markers[0]!=markers[2]&&markers[1]!=markers[2];
}
// Even user-defined special tokens may not be classified as control tokens.
// Explicitly reject all three template markers inside the plain span.
template<class Token,class IsSpecial>
bool valid_plain(std::span<const Token> tokens,const std::array<Token,3>& markers,Token vocab_size,IsSpecial special){
    if(tokens.empty())return false;
    for(auto id:tokens){
        if(id<0||id>=vocab_size||id==markers[0]||id==markers[1]||id==markers[2]||special(id))return false;
    }
    return true;
}
}
