#include "evaluation.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
namespace uft::evaluation {
namespace {
bool whitespace(char32_t c) {
    // Python str.isspace(), as used by SacreBLEU's whitespace removal.
    return (c>=9&&c<=13)||(c>=0x1c&&c<=0x20)||c==0x85||c==0xa0||c==0x1680||
           (c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000;
}
std::u32string scalars(std::string_view s) {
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
        if(!whitespace(cp))out.push_back(cp);
    }
    return out;
}
using Grams=std::map<std::u32string_view,std::uint64_t>;
Grams grams(std::u32string_view s,std::size_t n) {
    Grams out;
    if(s.size()>=n)for(std::size_t i=0;i<=s.size()-n;++i)++out[s.substr(i,n)];
    return out;
}
}
void Chrf::add(std::string_view hypothesis,std::string_view reference) {
    const auto h=scalars(hypothesis),r=scalars(reference);
    if(r.empty())throw std::invalid_argument("Empty evaluation reference.");
    // Compute per-segment clipped matches; never match across segment boundaries.
    std::array<Counts,6> delta{};
    for(std::size_t n=1;n<=6;++n){
        const auto hg=grams(h,n),rg=grams(r,n);
        auto& d=delta[n-1];
        d.hypothesis=h.size()>=n&&r.size()>=n?h.size()-n+1:0;
        d.reference=r.size()>=n?r.size()-n+1:0;
        for(const auto& [key,count]:hg)if(auto it=rg.find(key);it!=rg.end())d.matched+=std::min(count,it->second);
    }
    for(std::size_t i=0;i<6;++i){counts_[i].hypothesis+=delta[i].hypothesis;counts_[i].reference+=delta[i].reference;counts_[i].matched+=delta[i].matched;}
    ++segments_;
}
double Chrf::score() const noexcept {
    double p=0,r=0;unsigned effective=0;
    for(const auto& c:counts_){if(!c.hypothesis||!c.reference)continue;++effective;p+=static_cast<double>(c.matched)/c.hypothesis;r+=static_cast<double>(c.matched)/c.reference;}
    if(!effective||p+r==0)return 0;
    p/=effective;r/=effective;
    return 100*5*p*r/(4*p+r);
}
}
