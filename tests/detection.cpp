#include "core.hpp"
#include "detection.hpp"
#include <stdexcept>
#include <iostream>
namespace {
void require(bool v){if(!v)throw std::runtime_error("Language detection regression");}
struct Engine final:uft::Engine {
    std::string source;
    unsigned calls=0;
    uft::Capabilities capabilities()const override {uft::Capabilities c;c.languages={"en","id"};return c;}
    void load(const std::filesystem::path&,const uft::Resources&,std::stop_token,const uft::Progress&)override{}
    void unload()noexcept override{}
    uft::Result translate(const uft::Request& r,std::stop_token,const uft::Progress&)override{
        ++calls;source=r.source;uft::Result out;out.text="Terjemahan.";return out;
    }
};
}
int main(){
    try{
        require(uft::detect_language("123456789012345678901234567890").language.empty());
        require(uft::detect_language("Hello").language.empty());
        require(uft::detect_language("\xc0\xaf").language.empty());
        require(uft::detect_language(std::string(128*1024+1,'a')).language.empty());
#ifdef UFT_HAVE_CLD2
        const std::string english="This is a simple English paragraph about the weather. The sun is shining today, and we are going for a walk through the park before having lunch with our friends.";
        const std::string indonesian="Pada hari ini kami pergi ke pasar untuk membeli berbagai macam kebutuhan sehari-hari. Setelah itu kami kembali ke rumah dan menyiapkan makanan untuk keluarga.";
        require(uft::detect_language(english).language=="en");
        require(uft::detect_language(indonesian).language=="id");
        require(uft::detect_language("Сегодня мы отправились в магазин, чтобы купить необходимые продукты. После этого мы вернулись домой и приготовили ужин для всей семьи.").language.empty());
        require(uft::detect_language("I dag skal vi gå på tur i skogen sammen med familien. Etterpå kommer vi hjem for å spise middag og snakke om det vi har opplevd.").language.empty());
        Engine a,b;uft::Controller c(&a,&b);
        uft::Request r;r.source="auto";r.target="id";r.text=english;
        auto result=c.translate(r);
        require(result.error.empty()&&result.resolved_source=="en"&&a.source=="en"&&a.calls==1&&!result.warnings.empty());
        r.mode=uft::Mode::hybrid;result=c.translate(r);
        require(result.error.empty()&&result.resolved_source=="en"&&a.source=="en"&&b.source=="en"&&b.calls==1);
        r.target="en";require(!c.translate(r).error.empty()&&a.calls==2);
        r.target="id";r.text="Hi";require(!c.translate(r).error.empty()&&a.calls==2);
        r.text=english;r.glossary={{"weather","cuaca"}};
        require(!c.translate(r).error.empty()&&a.calls==2);
        r.glossary.clear();std::stop_source stop;stop.request_stop();
        require(c.translate(r,stop.get_token()).cancelled&&a.calls==2);
#else
        require(uft::detect_language("This is a sufficiently long English sentence for the test.").language.empty());
#endif
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
