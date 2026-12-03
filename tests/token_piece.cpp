#include "token_piece.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
int main(){
    using uft::token_piece::append;
    auto check=[](bool v){if(!v)throw std::runtime_error("Token piece regression");};
    std::string output="start";
    auto decode=[](char* p,int32_t){p[0]='a';p[1]='b';return 2;};
    check(append(output,7,decode)&&output=="startab");
    check(!append(output,8,decode)&&output=="startab");
    const std::string long_piece(500,'x');
    unsigned calls=0;
    auto large=[&](char* p,int32_t capacity){
        ++calls;
        if(capacity<500)return -500;
        std::copy(long_piece.begin(),long_piece.end(),p);
        return 500;
    };
    check(!append(output,506,large)&&calls==1&&output=="startab");
    check(append(output,507,large)&&calls==3&&output=="startab"+long_piece);
    auto rejects=[&](auto decoder){
        const auto previous=output;
        try{append(output,100000,decoder);}
        catch(const std::runtime_error&){return output==previous;}
        return false;
    };
    check(rejects([](char*,int32_t){return std::numeric_limits<int32_t>::min();}));
    check(rejects([](char*,int32_t){return 129;}));
    check(rejects([](char*,int32_t){return -64;}));
    check(rejects([](char*,int32_t capacity){return capacity==128?-200:199;}));
    check(rejects([](char*,int32_t capacity)->int{if(capacity==128)return -200;throw std::runtime_error("decode");}));
    check(append(output,507,[](char*,int32_t){return 0;}));
    std::string utf;
    check(append(utf,3,[](char* p,int32_t){p[0]=static_cast<char>(0xe3);return 1;}));
    check(append(utf,3,[](char* p,int32_t){p[0]=static_cast<char>(0x81);p[1]=static_cast<char>(0x82);return 2;}));
    check(utf=="あ");
}
