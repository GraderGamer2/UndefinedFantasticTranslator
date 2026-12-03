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
    // Count includes fixed prompt overhead, not just source text.
    auto prompt_count=[](std::string_view x){return x.size()+3;};
    const std::string doc="  Hello world!  Good morning!\r\n\t\r\n日本語。日本語。  ";
    const auto parts=plan_document(doc,16,prompt_count);
    std::string joined;
    std::size_t translated=0;
    for(const auto& p:parts){
        joined+=p.text;
        if(p.translate){require(prompt_count(p.text)<=16);++translated;}
    }
    require(joined==doc&&translated==4);
    require(!parts.front().translate&&parts.front().text=="  ");
    require(!parts.back().translate&&parts.back().text=="  ");
    const std::string unicode_doc="Hi!\u0085\u2028Bye!\u2029  End!";
    const auto unicode_parts=plan_document(unicode_doc,10,prompt_count);
    std::string unicode_joined;
    std::size_t unicode_translated=0;
    for(const auto& p:unicode_parts){
        unicode_joined+=p.text;
        if(p.translate){
            require(p.text=="Hi!"||p.text=="Bye!"||p.text=="End!");
            ++unicode_translated;
        }
    }
    require(unicode_joined==unicode_doc&&unicode_translated==3);
    const std::string spaced="\u3000Hi!\u00a0\u2028\u2002\u202f\u2029\u1680Bye!\u205f";
    const auto spaced_parts=plan_document(spaced,10,prompt_count);
    std::string spaced_joined;
    std::size_t spaced_translated=0;
    for(const auto& p:spaced_parts){
        spaced_joined+=p.text;
        if(p.translate){require(p.text=="Hi!"||p.text=="Bye!");++spaced_translated;}
    }
    require(spaced_joined==spaced&&spaced_translated==2);
    bool unbreakable=false;
    try{(void)plan_document("Short!\nabcdefghijklmnop",10,prompt_count);}
    catch(const std::runtime_error&){unbreakable=true;}
    require(unbreakable);
    bool blank=false;
    try{(void)plan_document(" \r\n\t",10,prompt_count);}
    catch(const std::runtime_error&){blank=true;}
    require(blank);
    std::string excessive;
    for(unsigned i=0;i<257;++i)excessive+="Hi!\n";
    bool limit=false;
    try{(void)plan_document(excessive,10,prompt_count);}
    catch(const std::runtime_error&){limit=true;}
    require(limit);
}
