#include "evaluation.hpp"
#include "evaluation_unicode.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
namespace uft::evaluation {
namespace {
using unicode::scalars;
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
