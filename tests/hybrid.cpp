#include "core.hpp"
#include "quality.hpp"
#include <iostream>
#include <stdexcept>
using namespace uft;
namespace {
void require(bool yes){if(!yes)throw std::runtime_error("Hybrid regression failed");}
struct Fake final:Engine {
    Fake* other=nullptr;
    bool resident=false, cancel=false, throws=false;
    unsigned calls=0;
    std::string answer,error;
    Request seen;
    Capabilities capabilities()const override {Capabilities c;c.languages={"en","id"};return c;}
    void load(const std::filesystem::path&,const Resources&,std::stop_token,const Progress&)override{}
    void unload()noexcept override{resident=false;}
    Result translate(const Request& r,std::stop_token,const Progress&)override {
        require(other&&!other->resident);
        resident=true;++calls;seen=r;
        if(throws)throw std::runtime_error("test");
        Result out;out.text=answer;out.error=error;out.cancelled=cancel;return out;
    }
};
}
int main(){
    try {
        auto eq=quality::compare("NASA {name} 2026\r\n%s","NASA {name} 2026\n%s");
        require(eq.placeholders&&eq.numbers&&eq.acronyms&&eq.line_breaks);
        auto bad=quality::compare("NASA $" "{name} {{user}} %d 23\n","ESA {name} {{other}} 24");
        require(!bad.placeholders&&!bad.numbers&&!bad.acronyms&&!bad.line_breaks&&bad.warnings().size()==4);
        require(quality::compare("%s %s {x}","{x} %s %s").placeholders);
        require(!quality::compare("%s %s","%s").placeholders);
        require(!quality::compare("%s %d","%d %s").placeholders);
        require(quality::compare("100%%","100%").placeholders);
        Fake n,l;n.other=&l;l.other=&n;
        Controller c(&n,&l);
        Request r;r.mode=Mode::hybrid;r.source="en";r.target="id";r.text="NASA {name} 23";
        n.answer="NASA {name} 23";l.answer="NASA {name} 24";
        auto a=c.translate(r);
        require(a.error.empty()&&a.primary_engine=="NMT"&&a.alternative_engine=="LLM"&&a.alternative==l.answer);
        require(n.calls==1&&l.calls==1&&!n.resident&&!l.resident);
        require(n.seen.text==r.text&&l.seen.text==r.text&&n.seen.mode==Mode::nmt&&l.seen.mode==Mode::llm&&!n.seen.resources.retain_model&&!l.seen.resources.retain_model);
        r.glossary={{"NASA","NASA"}};
        n.answer="NASA 23";l.answer="NASA {name} 23";
        a=c.translate(r);require(a.primary_engine=="LLM"&&a.alternative==n.answer);
        r.glossary={{"NASA","expected-term"}};
        a=c.translate(r);unsigned glossary_count=0;
        for(const auto& warning:a.warnings)if(warning.find("Glossary entry 1")!=std::string::npos)++glossary_count;
        require(glossary_count==2&&a.primary_engine=="LLM");
        r.text="device {name} 23";r.glossary={{"device","perangkat"}};
        n.answer="perangkat 23";l.answer="alat {name} 23";
        a=c.translate(r);require(a.primary_engine=="NMT");
        l.answer="perangkat {name} 23";
        a=c.translate(r);require(a.primary_engine=="LLM");
        r.text="NASA {name} 23";n.answer="NASA 23";
        r.glossary.clear();
        l.answer="NASA {name} 24";
        a=c.translate(r);require(a.primary_engine=="NMT"&&a.alternative==l.answer);
        // A placeholder fix must not hide a decimal/grouping value change.
        r.text="NASA {name} 1,234.50";
        n.answer="NASA 1.234,50";l.answer="NASA {name} 1,234.50";
        a=c.translate(r);require(a.primary_engine=="NMT");
        l.answer="NASA {name} 1.234,50";
        a=c.translate(r);require(a.primary_engine=="LLM");
        // A placeholder repair must not introduce a changed exponent sign.
        r.text="Dose {name} 1.25e-3";
        n.answer="Dosis 1,25e-3";l.answer="Dosis {name} 1,25e3";
        a=c.translate(r);require(a.primary_engine=="NMT");
        l.answer="Dosis {name} 1,25e-3";
        a=c.translate(r);require(a.primary_engine=="LLM");
        r.text="NASA {name} 23";n.answer="NASA 23";l.answer="NASA {name} 23";
        l.error="missing model";a=c.translate(r);require(a.error.empty()&&a.primary_engine=="NMT"&&a.alternative.empty()&&!a.warnings.empty());
        n.error="missing model";a=c.translate(r);require(!a.error.empty()&&a.text.empty());
        n.error.clear();l.error.clear();n.cancel=true;const auto before=l.calls;
        a=c.translate(r);require(a.cancelled&&a.text.empty()&&l.calls==before&&!n.resident&&!l.resident);
        n.cancel=false;l.cancel=true;a=c.translate(r);
        require(a.cancelled&&a.text.empty()&&a.alternative.empty()&&!n.resident&&!l.resident);
        l.cancel=false;n.answer=l.answer;a=c.translate(r);
        require(a.primary_engine=="NMT"&&a.text==a.alternative&&!a.warnings.empty());
        n.throws=true;a=c.translate(r);require(a.primary_engine=="LLM"&&!a.warnings.empty()&&!n.resident&&!l.resident);
        r.target="nb";const auto calls=n.calls;require(!c.translate(r).error.empty()&&n.calls==calls);
        r.target="id";r.mode=Mode::llm;a=c.translate(r);require(a.error.empty()&&a.primary_engine=="LLM");
        l.answer.assign(2*1024*1024+1,'x');a=c.translate(r);require(!a.error.empty()&&a.text.empty());
        n.throws=false;n.answer="Valid translation";r.mode=Mode::hybrid;
        a=c.translate(r);require(a.error.empty()&&a.primary_engine=="NMT"&&a.alternative.empty());
        r.mode=Mode::llm;l.answer="\u00a0\u3000\t";
        a=c.translate(r);require(!a.error.empty()&&a.text.empty());
        l.answer="partial";l.error="failed";a=c.translate(r);
        require(a.error=="failed"&&a.text.empty()&&a.alternative.empty());
        l.error.clear();l.cancel=true;a=c.translate(r);
        require(a.cancelled&&a.text.empty());l.cancel=false;
        const auto before_blank=l.calls;r.text="\u00a0\u3000\n";
        require(!c.translate(r).error.empty()&&l.calls==before_blank);
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
