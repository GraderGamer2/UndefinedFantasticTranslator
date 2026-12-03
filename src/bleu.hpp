#pragma once
#include "evaluation_unicode.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>
#include <utility>

namespace uft::evaluation {
// Development-only corpus BLEU-4, single reference, case-sensitive, 13a,
// exponential smoothing, effective order disabled. The caller restricts
// reported scores to languages for which Western 13a is appropriate.
inline bool bleu_13a_language(std::string_view language) noexcept {
    return language=="en"||language=="id"||language=="de"||language=="fr"||
           language=="es"||language=="nb"||language=="nn";
}
namespace bleu_detail {
inline void replace_all(std::u32string& s,std::u32string_view from,std::u32string_view to){
    auto pos=s.find(from);
    if(pos==std::u32string::npos)return;
    std::u32string out;out.reserve(s.size());
    std::size_t start=0;
    do{out.append(s,start,pos-start);out.append(to);start=pos+from.size();pos=s.find(from,start);}while(pos!=std::u32string::npos);
    out.append(s,start);s=std::move(out);
}
inline bool digit(char32_t c) noexcept { return c>=U'0'&&c<=U'9'; }
inline bool decimal_punctuation(char32_t c) noexcept { return c==U'.'||c==U','; }
// Reproduce the ordered, non-overlapping mteval-v13a punctuation passes
// documented by SacreBLEU 2.5.1. Operate on scalars, not UTF-8 bytes.
inline std::u32string tokenize(std::string_view text){
    auto s=unicode::scalars(text,false);
    while(!s.empty()&&unicode::whitespace(s.back()))s.pop_back();
    replace_all(s,U"<skipped>",U"");replace_all(s,U"-\n",U"");replace_all(s,U"\n",U" ");
    replace_all(s,U"&quot;",U"\"");replace_all(s,U"&amp;",U"&");
    replace_all(s,U"&lt;",U"<");replace_all(s,U"&gt;",U">");
    std::u32string padded=U" ";padded.reserve(s.size()+2);
    for(auto c:s){
        const bool punct=(c>=U'{'&&c<=U'~')||(c>=U'['&&c<=U'`')||
            (c>=U' '&&c<=U'&')||(c>=U'('&&c<=U'+')||(c>=U':'&&c<=U'@')||c==U'/';
        if(punct)padded+=U' ';
        padded+=c;
        if(punct)padded+=U' ';
    }
    padded+=U' ';
    for(unsigned pass=0;pass<3;++pass){
        std::u32string next;next.reserve(padded.size());
        for(std::size_t i=0;i<padded.size();){
            const auto a=padded[i];
            if(i+1<padded.size()){
                const auto b=padded[i+1];
                if((pass==0&&!digit(a)&&decimal_punctuation(b))||(pass==2&&digit(a)&&b==U'-')){
                    next+=a;next+=U' ';next+=b;next+=U' ';i+=2;continue;
                }
                if(pass==1&&decimal_punctuation(a)&&!digit(b)){
                    next+=U' ';next+=a;next+=U' ';next+=b;i+=2;continue;
                }
            }
            next+=a;++i;
        }
        padded=std::move(next);
    }
    return padded;
}
inline std::vector<std::u32string_view> words(std::u32string_view s){
    std::vector<std::u32string_view> out;
    for(std::size_t i=0;i<s.size();){
        while(i<s.size()&&unicode::whitespace(s[i]))++i;
        const auto start=i;
        while(i<s.size()&&!unicode::whitespace(s[i]))++i;
        if(start<i)out.push_back(s.substr(start,i-start));
    }
    return out;
}
using Gram=std::array<std::u32string_view,4>;
using Counts=std::map<Gram,std::uint64_t>;
inline Counts grams(const std::vector<std::u32string_view>& words,std::size_t n){
    Counts out;
    if(words.size()>=n)for(std::size_t i=0;i<=words.size()-n;++i){
        Gram key{};std::copy_n(words.begin()+i,n,key.begin());++out[key];
    }
    return out;
}
}
class Bleu {
    std::array<std::uint64_t,4> matched_{},total_{};
    std::uint64_t hyp_len_=0,ref_len_=0,segments_=0;
public:
    void add(std::string_view hypothesis,std::string_view reference){
        const auto h=bleu_detail::tokenize(hypothesis),r=bleu_detail::tokenize(reference);
        const auto hw=bleu_detail::words(h),rw=bleu_detail::words(r);
        std::array<std::uint64_t,4> matched{},total{};
        for(std::size_t n=1;n<=4;++n){
            const auto hg=bleu_detail::grams(hw,n),rg=bleu_detail::grams(rw,n);
            total[n-1]=hw.size()>=n?hw.size()-n+1:0;
            for(const auto& [key,count]:hg)if(auto it=rg.find(key);it!=rg.end())matched[n-1]+=std::min(count,it->second);
        }
        for(std::size_t i=0;i<4;++i){matched_[i]+=matched[i];total_[i]+=total[i];}
        hyp_len_+=hw.size();ref_len_+=rw.size();++segments_;
    }
    double score() const noexcept {
        if(!hyp_len_||!matched_[0]||!total_[3])return 0;
        double sum=0,smooth=1;
        for(std::size_t i=0;i<4;++i){
            double precision;
            if(matched_[i])precision=static_cast<double>(matched_[i])/total_[i];
            else{smooth*=2;precision=1/(smooth*total_[i]);}
            sum+=std::log(precision);
        }
        const double bp=hyp_len_<ref_len_?std::exp(1-static_cast<double>(ref_len_)/hyp_len_):1;
        return 100*bp*std::exp(sum/4);
    }
    std::uint64_t segments() const noexcept { return segments_; }
};
}
