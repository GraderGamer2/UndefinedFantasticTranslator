#include "segmentation.hpp"
#include <stdexcept>
#include <string>
using namespace uft::segmentation;
int main(){
    auto require=[](bool x){if(!x)throw std::runtime_error("Segmentation regression");};
    auto count=[](std::string_view s){return s.size();};
    auto check=[&](std::string_view text,std::size_t budget){
        const auto chunks=plan(text,budget,count);
        std::string rebuilt;
        for(const auto& c:chunks){require(!c.text.empty()&&count(c.text)<=budget);rebuilt+=c.text;rebuilt+=c.separator;}
        require(rebuilt==text);
        return chunks;
    };
    const auto a=check("Hello world!  Good morning! Another sentence!",26);
    // 12 + 2 + 13 = 27, so the first two do not fit in 26.
    require(a.size()==3&&a[0].text=="Hello world!"&&a[0].separator=="  ");
    const auto b=check("Hello world!  Good morning! Another sentence!",27);
    require(b.size()==2&&b[0].text=="Hello world!  Good morning!");
    const auto c=check("日本語。日本語。",12);
    require(c.size()==2&&c[0].separator.empty());
    const auto d=check("Price 12.50 USD! Next sentence!",20);
    require(d.size()==2&&d[0].text=="Price 12.50 USD!");
    bool failed=false;try{(void)plan("Dr. Smith spoke.",4,count);}catch(const std::runtime_error&){failed=true;}require(failed);
    failed=false;try{(void)plan("abcdefghijklmnop",4,count);}catch(const std::runtime_error&){failed=true;}require(failed);
    const auto e=check("First sentence. Second sentence.",17);
    require(e.size()==2&&e[0].text=="First sentence.");
}
