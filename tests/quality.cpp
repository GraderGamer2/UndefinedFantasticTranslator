#include "quality.hpp"
#include <stdexcept>
using namespace uft::quality;
int main(){
    const auto check=[](bool ok){if(!ok)throw std::runtime_error("Unicode quality regression");};
    check(compare("123","１２３").numbers);
    check(!uft::quality::has_text("\u00a0\u3000\u202f\t\n"));
    check(uft::quality::has_text("\u3000日本語"));
    check(!uft::quality::has_text("\xc0\xaf"));
    bool blank_rejected=false;
    try{(void)uft::quality::parse_glossary("\u3000 => word");}
    catch(const std::invalid_argument&){blank_rejected=true;}
    check(blank_rejected);
    for(const auto* separator:{"\u0085","\u2028","\u2029"}){
        bool rejected=false;
        try{validate_glossary({{std::string("a")+separator+"b","word"}});}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected);
        rejected=false;
        try{validate_glossary({{"word",std::string("a")+separator+"b"}});}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected);
    }
    check(compare("%2$s {0} %1$d","{0} %1$d %2$s").placeholders);
    check(!compare("Amount: %.2f","Jumlah: %.3f").placeholders);
    check(!compare("{price:.2f}","{price:.3f}").placeholders);
    check(compare("1,234.50","1.234,50","en","id").numbers);
    check(compare("1,234.50","1\u202f234,50","en","fr").numbers);
    check(compare("1,234.50","١٬٢٣٤٫٥٠","en","ar").numbers);
    check(compare("−12.5%","-12,5 %","en","de").numbers);
    check(!compare("1.234","1.234","en","id").numbers);
    check(!compare("1,234","1,234","en","id").numbers);
    check(!compare("12.50","50.12","en","en").numbers);
    check(!compare("08:30","30:08","en","de").numbers);
    check(!compare("2026-12-03","2026-03-12","en","id").numbers);
    check(compare("2026-12-03","2026-12-03","en","id").numbers);
    check(!compare("1,23,456","123456","en","id").numbers);
    check(!compare("0.01","0,10","en","id").numbers);
    check(!compare("0001","1","en","id").numbers);
    check(!compare("1.20","1,2","en","id").numbers);
    check(!compare("12%","12","en","id").numbers);
    check(compare("1.25E-3","1,25e-3","en","id").numbers);
    check(compare("1e+3","１Ｅ３","en","ja").numbers);
    check(compare("1e-3","١e−٣","en","ar").numbers);
    check(!compare("1e-3","1e3","en","id").numbers);
    check(!compare("1e-3","1e+3","en","id").numbers);
    check(!compare("1e3 2e4","1e4 2e3","en","id").numbers);
    check(!compare("1.20e3","1,2e3","en","id").numbers);
    check(!compare("1e-3%","1e-3","en","id").numbers);
    check(compare("1,234","1234","en","ja").numbers);
    check(compare("123","١٢٣").numbers);
    check(compare("123","۱۲۳").numbers);
    check(!compare("123","١٢٤").numbers);
    check(compare("−１２％","-12%").numbers);
    check(!compare("-12%","12%").numbers);
    check(!compare("12%","12").numbers);
    check(compare("2026-12-03","2026/12/03").numbers);
    check(compare("A\u0308Ö","ÄÖ").acronyms);
    check(!compare("ÄÖ","ÄÜ").acronyms);
    check(compare("CPU性能","CPU performance").acronyms);
    check(!compare("CPU性能","GPU performance").acronyms);
    check(compare("CPU性能","性能CPU").acronyms);
    check(compare("Hello","bonjour").acronyms);
    check(compare("a\r\nb","a\u2028b").line_breaks);
    check(!compare("a\u2029b","ab").line_breaks);
    check(!compare("\xc0\xaf","x").valid_unicode);
    check(compare("","").valid_unicode);
    auto g=parse_glossary("CPU => prosesor\r\n持続可能性 => keberlanjutan\n");
    check(g.size()==2);
    const auto unicode=parse_glossary("\u3000CPU => prosesor\u00a0\u0085\u2028持続可能性 => keberlanjutan\u2029\u2003");
    check(unicode.size()==2&&unicode[0].source=="CPU"&&unicode[0].target=="prosesor"&&unicode[1].source=="持続可能性");
    check(parse_glossary("\u3000\u2028\u00a0").empty());
    check(glossary_warnings("CPU 持続可能性","prosesor keberlanjutan",g).empty());
    check(glossary_warnings("CPU CPU","prosesor",g).size()==1);
    check(glossary_warnings("unrelated","unrelated",g).empty());
    auto n=parse_glossary("Cafe\u0301 => Café");
    check(glossary_warnings("Café","Cafe\u0301",n).empty());
    bool refused=false;try{parse_glossary("CPU => ");}catch(const std::invalid_argument&){refused=true;}check(refused);
    refused=false;try{parse_glossary("a => b => c");}catch(const std::invalid_argument&){refused=true;}check(refused);
}
