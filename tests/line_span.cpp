#include "line_span.hpp"
#include <array>
#include <stdexcept>
#include <string>
#include <string_view>
using uft::segmentation::line_span;
using uft::segmentation::line_body;
int main(){
    auto check=[](bool ok){if(!ok)throw std::runtime_error("Line span regression");};
    using namespace std::literals;
    constexpr auto mixed="\r\n日本語\u0085\u2028العربية\u2029a\rb\nc"sv;
    constexpr std::array bodies{""sv,"日本語"sv,""sv,"العربية"sv,"a"sv,"b"sv,"c"sv};
    constexpr std::array separators{"\r\n"sv,"\u0085"sv,"\u2028"sv,"\u2029"sv,"\r"sv,"\n"sv,""sv};
    std::size_t pos=0;
    std::string reconstructed;
    for(std::size_t i=0;i<bodies.size();++i){
        auto span=line_span(mixed,pos);
        check(span.end>=pos&&span.next>=span.end&&span.next<=mixed.size());
        check(mixed.substr(pos,span.end-pos)==bodies[i]);
        check(mixed.substr(span.end,span.next-span.end)==separators[i]);
        reconstructed+=mixed.substr(pos,span.next-pos);pos=span.next;
    }
    check(pos==mixed.size()&&reconstructed==mixed);
    check(line_span("",0).next==0);
    check(line_span("x\r",0).next==2);
    check(line_span("x\u202f\u00a0\u2014y",0).end==10);
    check(line_span("\xe2",0).next==1);
    check(line_span("\xc2",0).next==1);
    check(line_span("\xe2\x80",0).next==2);
    std::string large(128*1024,'a');large+="\u2029";
    check(line_span(large,0).end==128*1024&&line_span(large,0).next==large.size());
    constexpr auto spaces=" \t\u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u202f\u205f\u3000"sv;
    const auto blank=line_body(spaces);
    check(blank.first==spaces.size()&&blank.end==spaces.size());
    const std::string padded=std::string(spaces)+"日本\u00a0語"+std::string(spaces);
    const auto body=line_body(padded);
    check(body.first==spaces.size()&&std::string_view(padded).substr(body.first,body.end-body.first)=="日本\u00a0語");
    for(auto text:{"\u200b"sv,"\u2060"sv,"\u0085"sv,"\u2028"sv,"\u2029"sv,"\v"sv,"\f"sv,"é"sv,"𐐀"sv}){
        const auto b=line_body(text);check(b.first==0&&b.end==text.size());
    }
    check(line_body("").first==0&&line_body("").end==0);
    check(line_body(" x ").first==1&&line_body(" x ").end==2);
    check(line_body("\xe2\x80").end==2);
}
