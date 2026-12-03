#include "quality.hpp"
#include <algorithm>
#include <cstddef>
namespace uft::quality {
namespace {
using Tokens = std::vector<std::string_view>;
constexpr bool digit(char c) { return c >= '0' && c <= '9'; }
constexpr bool upper(char c) { return c >= 'A' && c <= 'Z'; }
constexpr bool alpha(char c) { return upper(c) || (c >= 'a' && c <= 'z'); }
constexpr bool ident(char c) { return alpha(c) || digit(c) || c == '_'; }
Tokens numbers(std::string_view s) {
    Tokens out;
    for (std::size_t i=0;i<s.size();) {
        if (!digit(s[i])) { ++i; continue; }
        const auto start=i++;
        while(i<s.size() && digit(s[i])) ++i;
        out.push_back(s.substr(start,i-start));
    }
    std::sort(out.begin(),out.end());
    return out;
}
Tokens acronyms(std::string_view s) {
    Tokens out;
    for(std::size_t i=0;i<s.size();) {
        if(!ident(s[i])) {++i;continue;}
        const auto start=i++;
        while(i<s.size() && ident(s[i])) ++i;
        auto word=s.substr(start,i-start);
        if(word.size()>=2 && std::all_of(word.begin(),word.end(),upper)) out.push_back(word);
    }
    std::sort(out.begin(),out.end());
    return out;
}
struct Placeholders {
    Tokens named, positional;
    bool operator==(const Placeholders&) const = default;
};
Placeholders placeholders(std::string_view s) {
    Placeholders out;
    for(std::size_t i=0;i<s.size();) {
        const auto start=i;
        // Limited template grammar: simple named braces and common printf tokens.
        if(s[i]=='%' && i+1<s.size()) {
            if(s[i+1]=='%') {i+=2;continue;}
            if(std::string_view("sdifux").find(s[i+1])!=std::string_view::npos) {
                out.positional.push_back(s.substr(i,2));i+=2;continue;
            }
        }
        std::size_t p=i;
        if(s[p]=='$' && p+1<s.size() && s[p+1]=='{') ++p;
        if(s[p]!='{') {++i;continue;}
        const bool doubled=p==i && p+1<s.size() && s[p+1]=='{';
        p+=doubled?2:1;
        if(p>=s.size() || !(alpha(s[p])||s[p]=='_')) {++i;continue;}
        ++p;
        while(p<s.size() && ident(s[p])) ++p;
        if(p<s.size() && s[p]=='}' && (!doubled || (p+1<s.size() && s[p+1]=='}'))) {
            i=p+(doubled?2:1);
            out.named.push_back(s.substr(start,i-start));
        } else ++i;
    }
    // Named placeholders may move with grammar; unnumbered printf arguments must not reorder.
    std::sort(out.named.begin(),out.named.end());
    return out;
}
std::size_t breaks(std::string_view s) {
    std::size_t n=0;
    for(std::size_t i=0;i<s.size();++i) {
        if(s[i]=='\r') {++n;if(i+1<s.size()&&s[i+1]=='\n')++i;}
        else if(s[i]=='\n')++n;
    }
    return n;
}
}
Evidence compare(std::string_view src,std::string_view candidate) {
    return {placeholders(src)==placeholders(candidate),numbers(src)==numbers(candidate),
            acronyms(src)==acronyms(candidate),breaks(src)==breaks(candidate)};
}
std::vector<std::string> Evidence::warnings() const {
    std::vector<std::string> out;
    if(!placeholders)out.emplace_back("Template placeholders differ; check formatting tokens.");
    if(!numbers)out.emplace_back("ASCII digit sequences differ; verify values, dates and localized number formatting.");
    if(!acronyms)out.emplace_back("Uppercase ASCII acronyms differ; verify names and terminology.");
    if(!line_breaks)out.emplace_back("Line-break count differs; verify paragraph formatting.");
    return out;
}
}
