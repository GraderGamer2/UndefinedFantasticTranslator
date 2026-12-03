#include "quality.hpp"
#include "numeric_format.hpp"
#include <algorithm>
#include <cstddef>
#include <glib.h>
#include <memory>
#include <stdexcept>
#include <utility>
namespace uft::quality {
bool valid_utf8(std::string_view text) noexcept {
    return text.empty() || (text.size()<=static_cast<std::size_t>(G_MAXSSIZE) &&
        g_utf8_validate(text.data(),static_cast<gssize>(text.size()),nullptr));
}
namespace {
std::string nfc(std::string_view text) {
    if(text.empty())return {};
    if(!valid_utf8(text))throw std::invalid_argument("Invalid UTF-8.");
    std::unique_ptr<gchar,decltype(&g_free)> normalized(g_utf8_normalize(text.data(),static_cast<gssize>(text.size()),G_NORMALIZE_DEFAULT_COMPOSE),g_free);
    if(!normalized)throw std::runtime_error("Unicode normalization failed.");
    return normalized.get();
}
// Only call with validated nonempty UTF-8. Advance within the supplied view.
gunichar next(std::string_view s,std::size_t& pos) {
    const auto* p=s.data()+pos;
    const auto cp=g_utf8_get_char(p);
    pos+=static_cast<std::size_t>(g_utf8_next_char(p)-p);
    return cp;
}
std::string_view trim(std::string_view s) {
    const auto start=s.find_first_not_of(" \t");
    if(start==std::string_view::npos)return {};
    return s.substr(start,s.find_last_not_of(" \t")-start+1);
}
std::size_t occurrences(std::string_view text,std::string_view phrase) {
    std::size_t count=0,pos=0;
    while((pos=text.find(phrase,pos))!=std::string_view::npos){++count;pos+=phrase.size();}
    return count;
}
using Tokens = std::vector<std::string_view>;
constexpr bool digit(char c) { return c >= '0' && c <= '9'; }
constexpr bool upper(char c) { return c >= 'A' && c <= 'Z'; }
constexpr bool alpha(char c) { return upper(c) || (c >= 'a' && c <= 'z'); }
constexpr bool ident(char c) { return alpha(c) || digit(c) || c == '_'; }
std::vector<std::string> numbers(std::string_view s) {
    std::vector<std::string> out;
    std::string run;
    gunichar previous=0;
    char sign=0;
    auto flush=[&]{
        if(!run.empty()){out.push_back(std::move(run));run.clear();}
    };
    for(std::size_t pos=0;pos<s.size();){
        const auto cp=next(s,pos);
        const int d=g_unichar_digit_value(cp);
        if(d>=0) {
            if(run.empty()&&sign)run+=sign;
            run+=static_cast<char>('0'+d);
            sign=0;
        } else {
            if(!run.empty()&&(cp=='%'||cp==0x066a||cp==0xff05))run+='%';
            flush();
            sign=0;
            // Recognize a sign only at the start or after space/open bracket;
            // do not interpret hyphens inside date/identifier strings as signs.
            if(previous==0||g_unichar_isspace(previous)||previous=='('||previous=='['){
                if(cp=='-'||cp==0x2212||cp==0xff0d)sign='-';
                else if(cp=='+'||cp==0xff0b)sign='+';
            }
        }
        previous=cp;
    }
    flush();
    std::sort(out.begin(),out.end());
    return out;
}
// Keep numeric punctuation only between digits. Do not interpret
// date/time/range/identifier punctuation as a decimal/group separator.
char numeric_separator(gunichar cp){
    switch(cp){
        case '.':case 0xff0e:return '.';
        case ',':case 0xff0c:return ',';
        case 0xa0:case 0x202f:return '~';
        case 0x066b:return 'D';
        case 0x066c:return 'G';
        case ':':case 0xff1a:return ':';
        case '/':case 0xff0f:return '/';
        case '-':case 0x2212:case 0xff0d:return '-';
        default:return 0;
    }
}
char numeric_sign(gunichar cp){
    if(cp=='-'||cp==0x2212||cp==0xff0d)return '-';
    if(cp=='+'||cp==0xff0b)return '+';
    return 0;
}
bool percent_mark(gunichar cp){return cp=='%'||cp==0x066a||cp==0xff05;}
std::vector<std::string> localized_numbers(std::string_view text,std::string_view lang){
    std::vector<std::string> out;
    gunichar previous=0;
    for(std::size_t pos=0;pos<text.size();){
        auto cp=next(text,pos);
        std::string token;
        if(numeric_sign(cp)&&(previous==0||g_unichar_isspace(previous)||previous=='('||previous=='[')){
            auto look=pos;
            if(look<text.size()&&g_unichar_digit_value(next(text,look))>=0){
                token+=numeric_sign(cp);cp=next(text,pos);
            }
        }
        auto d=g_unichar_digit_value(cp);
        if(d<0){previous=cp;continue;}
        token+=static_cast<char>('0'+d);
        previous=cp;
        while(pos<text.size()){
            auto look=pos;
            auto c=next(text,look);
            const auto value=g_unichar_digit_value(c);
            if(value>=0){token+=static_cast<char>('0'+value);pos=look;previous=c;continue;}
            const auto sep=numeric_separator(c);
            auto after=look;
            if(sep&&after<text.size()&&g_unichar_digit_value(next(text,after))>=0){
                token+=sep;pos=look;previous=c;continue;
            }
            // Percentage spacing is allowed, but never merge across lines.
            if(c==' '||c==0xa0||c==0x202f){
                while(look<text.size()){
                    auto p=look;const auto space=next(text,p);
                    if(space!=' '&&space!=0xa0&&space!=0x202f)break;
                    look=p;
                }
                if(look<text.size()){auto end=look;auto mark=next(text,end);
                    if(percent_mark(mark)){token+='%';pos=end;previous=mark;}}
            }else if(percent_mark(c)){token+='%';pos=look;previous=c;}
            break;
        }
        out.push_back(numeric::canonical(token,lang));
    }
    std::sort(out.begin(),out.end());
    return out;
}
Tokens acronyms(std::string_view s) {
    Tokens out;
    for(std::size_t pos=0;pos<s.size();){
        const auto start=pos;
        const auto first=next(s,pos);
        if(!(g_unichar_isalnum(first)||first=='_'))continue;
        const auto cased=[](gunichar cp){return g_unichar_isupper(cp)||g_unichar_islower(cp)||g_unichar_istitle(cp);};
        const bool first_cased=cased(first);
        bool uppercase=g_unichar_isupper(first);
        std::size_t letters=uppercase?1:0;
        while(pos<s.size()){
            auto end=pos;
            const auto cp=next(s,end);
            if(!(g_unichar_isalnum(cp)||g_unichar_ismark(cp)||cp=='_'))break;
            // Separate cased words from adjacent uncased-script letters, e.g. CPU性能.
            if(g_unichar_isalpha(first)&&g_unichar_isalpha(cp)&&cased(cp)!=first_cased)break;
            if(!g_unichar_ismark(cp)){
                uppercase=uppercase&&g_unichar_isupper(cp);
                if(g_unichar_isupper(cp))++letters;
            }
            pos=end;
        }
        if(uppercase&&letters>=2)out.push_back(s.substr(start,pos-start));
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
    for(std::size_t i=0;i<s.size();) {
        const auto cp=next(s,i);
        if(cp=='\r') {++n;if(i<s.size()&&s[i]=='\n')++i;}
        else if(cp=='\n'||cp==0x85||cp==0x2028||cp==0x2029)++n;
    }
    return n;
}
}
Evidence compare(std::string_view src,std::string_view candidate,std::string_view source_lang,std::string_view target_lang) {
    if(!valid_utf8(src)||!valid_utf8(candidate))return {false,false,false,false,false};
    // Canonical normalization is for comparison only, never output rewriting.
    const auto a=nfc(src),b=nfc(candidate);
    const bool localized=numeric::known(source_lang)&&numeric::known(target_lang);
    const bool equal_numbers=localized?localized_numbers(src,source_lang)==localized_numbers(candidate,target_lang):numbers(src)==numbers(candidate);
    return {placeholders(src)==placeholders(candidate),equal_numbers,
            acronyms(a)==acronyms(b),breaks(src)==breaks(candidate),true};
}
std::vector<std::string> Evidence::warnings() const {
    std::vector<std::string> out;
    if(!valid_unicode){out.emplace_back("Invalid UTF-8; structural checks unavailable.");return out;}
    if(!placeholders)out.emplace_back("Template placeholders differ; check formatting tokens.");
    if(!numbers)out.emplace_back("Numeric values, precision or formatting differ; verify numbers, signs, percentages and dates.");
    if(!acronyms)out.emplace_back("Uppercase Unicode letter sequences differ; verify acronyms, names and terminology.");
    if(!line_breaks)out.emplace_back("Line-break count differs; verify paragraph formatting.");
    return out;
}
void validate_glossary(const Glossary& glossary) {
    if(glossary.size()>64)throw std::invalid_argument("Glossary supports at most 64 entries.");
    std::size_t bytes=0;
    for(const auto& term:glossary){
        for(const auto* value:{&term.source,&term.target}){
            if(value->empty()||value->size()>512||trim(*value).empty()||
               !valid_utf8(*value)||value->find_first_of("\r\n")!=std::string::npos)
                throw std::invalid_argument("Invalid glossary phrase (1–512 UTF-8 bytes, single line).");
            bytes+=value->size();
        }
        if(bytes>8192)throw std::invalid_argument("Glossary exceeds 8 KiB.");
    }
}
Glossary parse_glossary(std::string_view text) {
    if(text.size()>8192||!valid_utf8(text))throw std::invalid_argument("Glossary must be valid UTF-8 and at most 8 KiB.");
    Glossary entries;
    while(!text.empty()){
        const auto end=text.find('\n');
        auto line=text.substr(0,end);
        text=end==std::string_view::npos?std::string_view{}:text.substr(end+1);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        line=trim(line);
        if(line.empty())continue;
        const auto split=line.find(" => ");
        if(split==std::string_view::npos||line.find(" => ",split+4)!=std::string_view::npos)
            throw std::invalid_argument("Use one source phrase => expected target phrase per line.");
        entries.push_back({std::string(trim(line.substr(0,split))),std::string(trim(line.substr(split+4)))});
        if(entries.size()>64)throw std::invalid_argument("Glossary supports at most 64 entries.");
    }
    validate_glossary(entries);
    return entries;
}
std::vector<std::string> glossary_warnings(std::string_view source,std::string_view candidate,const Glossary& glossary) {
    if(glossary.empty())return {};
    validate_glossary(glossary);
    const auto a=nfc(source),b=nfc(candidate);
    std::vector<std::string> warnings;
    for(std::size_t i=0;i<glossary.size();++i){
        const auto& term=glossary[i];
        const auto wanted=occurrences(a,nfc(term.source));
        if(wanted&&occurrences(b,nfc(term.target))<wanted)
            warnings.push_back("Glossary entry "+std::to_string(i+1)+": expected target phrase is missing or occurs fewer times; review terminology.");
    }
    return warnings;
}
}
