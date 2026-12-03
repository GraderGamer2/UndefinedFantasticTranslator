#pragma once
#include <cstddef>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace uft::segmentation {
// Views borrow the original validated UTF-8 line. Every source byte is
// represented exactly once by a chunk or its following separator.
struct Chunk { std::string_view text, separator; };
namespace detail {
inline bool space(char c){return c==' '||c=='\t';}
inline bool ascii_letter(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
inline bool plausible_period(std::string_view s,std::size_t i,std::size_t after){
    // Conservative rule: avoid decimals, initials, short abbreviations,
    // ellipses, and lower-case continuations. Not a full sentence parser.
    if(i==0||after>=s.size()||!space(s[after]))return false;
    std::size_t begin=i;
    while(begin&&ascii_letter(s[begin-1]))--begin;
    if(i-begin<=3)return false;
    const auto word=s.substr(begin,i-begin);
    if(word=="Prof"||word=="prof"||word=="Drs"||word=="Assoc"||word=="approx"||word=="Approx")return false;
    if(begin&&s[begin-1]=='.')return false;
    while(after<s.size()&&space(s[after]))++after;
    if(after==s.size())return false;
    const auto c=static_cast<unsigned char>(s[after]);
    return (c>='A'&&c<='Z')||c>=0x80;
}
struct Boundary { std::size_t end, next; };
inline std::vector<Boundary> boundaries(std::string_view s){
    std::vector<Boundary> out;
    for(std::size_t i=0;i<s.size();){
        const auto tail=s.substr(i);
        std::size_t n=0;bool adjacent=false;
        if(tail.starts_with("。")||tail.starts_with("！")||tail.starts_with("？")){n=3;adjacent=true;}
        else if(tail.starts_with("؟"))n=2;
        else if(s[i]=='!'||s[i]=='?')n=1;
        else if(s[i]=='.'&&plausible_period(s,i,i+1))n=1;
        if(!n){++i;continue;}
        auto end=i+n;
        // Keep consecutive strong sentence marks together.
        while(end<s.size()){
            auto more=s.substr(end);
            if(more.starts_with("！")||more.starts_with("？")||more.starts_with("。"))end+=3;
            else if(more.starts_with("؟"))end+=2;
            else if(s[end]=='!'||s[end]=='?')++end;
            else break;
        }
        auto next=end;
        while(next<s.size()&&space(s[next]))++next;
        if(next<s.size()&&(adjacent||next>end)){
            out.push_back({end,next});
            if(out.size()>4096)throw std::runtime_error("Too many sentence boundaries; translate smaller sections.");
        }
        i=next;
    }
    out.push_back({s.size(),s.size()});
    return out;
}
}
// Count is the real tokenizer, not a byte/word estimate. Never split a
// sentence arbitrarily. Greedily preserve as much adjacent context as fits.
// Call on an oversized, trimmed, valid UTF-8 line only.
template<class Count>
std::vector<Chunk> plan(std::string_view line,std::size_t budget,Count count){
    if(line.empty()||budget==0)throw std::invalid_argument("Invalid segmentation input.");
    const auto bounds=detail::boundaries(line);
    std::vector<Chunk> out;
    std::size_t start=0,i=0;
    while(start<line.size()){
        std::size_t best=i;
        bool fits=false;
        for(;i<bounds.size();++i){
            const auto& b=bounds[i];
            const auto tokens=count(line.substr(start,b.end-start));
            if(tokens==0||tokens>budget)break;
            best=i;fits=true;
        }
        if(!fits)throw std::runtime_error("A sentence exceeds the model token budget or has no safe split boundary. Split it manually.");
        const auto& b=bounds[best];
        out.push_back({line.substr(start,b.end-start),line.substr(b.end,b.next-b.end)});
        if(out.size()>256)throw std::runtime_error("Too many translation segments; use smaller sections.");
        start=b.next;
        i=best+1;
    }
    return out;
}
// Oversized LLM documents: preserve original whitespace/line boundaries
// outside translated spans. The caller counts the complete model prompt,
// including its instruction and control tokens. Plan everything before decoding.
struct DocumentPart { std::string_view text; bool translate; };
template<class Count>
std::vector<DocumentPart> plan_document(std::string_view source,std::size_t budget,Count count){
    if(source.empty()||!budget)throw std::invalid_argument("Invalid document segmentation input.");
    std::vector<DocumentPart> out;
    std::size_t translated=0;
    auto add=[&](std::string_view text,bool translate){
        if(text.empty())return;
        if(translate&&++translated>256)throw std::runtime_error("Too many translation segments; use smaller sections.");
        // Merge contiguous literal spans without allocating or copying text.
        if(!translate&&!out.empty()&&!out.back().translate&&out.back().text.data()+out.back().text.size()==text.data()){
            out.back().text=std::string_view(out.back().text.data(),out.back().text.size()+text.size());
        }else out.push_back({text,translate});
        if(out.size()>1024)throw std::runtime_error("Too many document parts; use smaller sections.");
    };
    for(std::size_t pos=0;pos<source.size();){
        auto end=source.find_first_of("\r\n",pos);
        if(end==std::string_view::npos)end=source.size();
        auto next=end;
        if(next<source.size()){
            ++next;
            if(source[end]=='\r'&&next<source.size()&&source[next]=='\n')++next;
        }
        const auto line=source.substr(pos,end-pos);
        const auto first=line.find_first_not_of(" \t");
        if(first==std::string_view::npos)add(source.substr(pos,next-pos),false);
        else {
            const auto last=line.find_last_not_of(" \t")+1;
            const auto body=line.substr(first,last-first);
            add(line.substr(0,first),false);
            const auto tokens=count(body);
            if(tokens&&tokens<=budget)add(body,true);
            else {
                for(const auto& part:plan(body,budget,count)){
                    add(part.text,true);
                    add(part.separator,false);
                }
            }
            add(source.substr(pos+last,next-pos-last),false);
        }
        pos=next;
    }
    if(!translated)throw std::runtime_error("No translatable document segments.");
    return out;
}
}
