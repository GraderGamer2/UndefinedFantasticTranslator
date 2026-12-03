#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace uft::token_piece {
// Decode directly into the bounded accumulated output. Normal small pieces
// need no temporary owning string. Decode returns length or negative required
// capacity, matching llama_token_to_piece. Preserve raw bytes until final UTF-8
// validation because one Unicode scalar may span several model tokens.
template<class Decode>
bool append(std::string& output,std::size_t limit,Decode decode){
    if(output.size()>limit)return false;
    std::array<char,128> small;
    const auto n=decode(small.data(),static_cast<int32_t>(small.size()));
    if(n>=0){
        const auto count=static_cast<std::size_t>(n);
        if(count>small.size())throw std::runtime_error("Invalid token piece size.");
        if(count>limit-output.size())return false;
        output.append(small.data(),count);
        return true;
    }
    if(n < -65536)throw std::runtime_error("Invalid token piece size.");
    const auto needed=static_cast<std::size_t>(-n);
    if(needed<=small.size())throw std::runtime_error("Inconsistent token piece size.");
    if(needed>limit-output.size())return false;
    const auto original=output.size();
    output.resize(original+needed);
    try{
        const auto got=decode(output.data()+original,static_cast<int32_t>(needed));
        if(got<0||static_cast<std::size_t>(got)!=needed)
            throw std::runtime_error("Token decoding failed.");
    }catch(...){
        output.resize(original);
        throw;
    }
    return true;
}
}
