#pragma once
#include <algorithm>
#include <string_view>
#include <vector>
namespace uft::placeholder_check {
struct Tokens {
    std::vector<std::string_view> named, positional;
    bool operator==(const Tokens&)const=default;
};
inline bool digit(char c){return c>='0'&&c<='9';}
inline bool letter(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
inline bool ident(char c){return letter(c)||digit(c)||c=='_';}
inline void digits(std::string_view s,std::size_t& p){while(p<s.size()&&digit(s[p]))++p;}
inline bool argument(std::string_view s,std::size_t& p){
    auto q=p;
    digits(s,q);
    if(q==p||s[p]=='0'||q>=s.size()||s[q]!='$')return false;
    p=q+1;return true;
}
// Conservative subset of printf. Never executes formatting.
inline std::size_t printf_end(std::string_view s,std::size_t start,bool& numbered){
    auto p=start+1;
    numbered=argument(s,p);
    while(p<s.size()&&std::string_view("-+#0'").find(s[p])!=std::string_view::npos)++p;
    auto field=[&]{
        if(p<s.size()&&s[p]=='*'){
            ++p;
            return argument(s,p)==numbered;
        }
        digits(s,p);return true;
    };
    if(!field())return start;
    if(p<s.size()&&s[p]=='.'){++p;if(!field())return start;}
    if(s.substr(p).starts_with("hh")||s.substr(p).starts_with("ll"))p+=2;
    else if(p<s.size()&&std::string_view("hljztL").find(s[p])!=std::string_view::npos)++p;
    if(p>=s.size()||p-start>64||
       std::string_view("diouxXfFeEgGaAcspn").find(s[p])==std::string_view::npos)return start;
    if(p+1<s.size()&&letter(s[p+1]))return start;
    return p+1;
}
inline Tokens extract(std::string_view s){
    Tokens out;
    for(std::size_t i=0;i<s.size();){
        const auto start=i;
        if(s[i]=='%'&&i+1<s.size()){
            if(s[i+1]=='%'){i+=2;continue;}
            bool numbered=false;
            const auto end=printf_end(s,i,numbered);
            if(end!=i){
                (numbered?out.named:out.positional).push_back(s.substr(i,end-i));
                i=end;continue;
            }
        }
        auto p=i;
        if(s[p]=='$'&&p+1<s.size()&&s[p+1]=='{')++p;
        if(s[p]!='{'){++i;continue;}
        const bool doubled=p==i&&p+1<s.size()&&s[p+1]=='{';
        p+=doubled?2:1;
        const auto identifier=p;
        if(p<s.size()&&digit(s[p]))digits(s,p);
        else if(p<s.size()&&(letter(s[p])||s[p]=='_')){
            ++p;while(p<s.size()&&ident(s[p]))++p;
        }
        if(p==identifier){i=identifier;continue;}
        // Simple format suffix, e.g. {price:.2f}; no nested replacements.
        if(!doubled&&p<s.size()&&s[p]==':'&&start==identifier-1){
            const auto colon=p++;
            while(p<s.size()&&p-colon<=64&&
                  (ident(s[p])||std::string_view(".<>=+-,%#^").find(s[p])!=std::string_view::npos))++p;
            if(p==colon+1){i=identifier;continue;}
        }
        if(p<s.size()&&p-start<=128&&s[p]=='}'&&
           (!doubled||(p+1<s.size()&&s[p+1]=='}'))){
            i=p+(doubled?2:1);
            out.named.push_back(s.substr(start,i-start));
        }else i=identifier;
    }
    std::sort(out.named.begin(),out.named.end());
    return out;
}
}
