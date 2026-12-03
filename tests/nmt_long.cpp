// Explicit real-model diagnostic, not an offline unit test.
#include "nmt.hpp"
#include "segmentation.hpp"
#include "quality.hpp"
#include <sentencepiece_processor.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
constexpr std::array<std::string_view,5> passages{
    "The public library opens early on weekdays and closes before dinner. Visitors can borrow books, read newspapers, or study in a quiet room. A small desk near the entrance provides information about the collection. The librarian checks returned books and puts them back on the correct shelves. When a book is damaged, staff repair it if possible. People who cannot visit the building can ask about delivery services. Students often meet in a separate room to work together on school projects. The library also organizes talks about local history and science. Families are invited to attend weekend activities without paying a fee. The staff encourage everyone to treat shared resources with care and respect.",
    "A community garden occupies an empty piece of land beside the railway station. Volunteers remove weeds and prepare the soil before the rainy season. Each group is responsible for a small area where vegetables and flowers are planted. Rainwater is collected in covered containers and used when the weather becomes dry. The gardeners compare different methods and write down what they learn throughout the year. Children visit the garden to understand how seeds develop into healthy plants. Local shops donate tools that are no longer needed but still work properly. The group shares the harvest with neighbors who have difficulty buying fresh food. Nobody is required to participate every week. The organizers try to make the garden welcoming to people with different schedules and abilities.",
    "The transport department is planning to improve the bus service in several neighborhoods. Engineers first study the roads and observe where passengers usually wait. They collect information about travel times during the morning and evening. Some routes have more passengers than others, especially near schools and hospitals. The proposed timetable will reduce unnecessary delays without removing important stops. Drivers will receive updated instructions before the changes take effect. Passengers can submit comments at public meetings or through a simple online form. A printed version of the new timetable will be available at major stations. The department will review the results after several months of operation. If the changes cause problems, the timetable can be adjusted using feedback from the community.",
    "A technician inspected the computers in a small office after a period of unusually warm weather. Several machines were covered with dust, and their cooling fans were making more noise than usual. The technician disconnected the power before opening the cases and cleaned the vents carefully. Important files had already been backed up to a separate storage device. After replacing a damaged cable, the technician tested each computer with a normal workload. Temperatures were recorded during the test to check whether the cooling system was working correctly. No changes were made to the documents stored on the machines. Staff received instructions about keeping the air vents clear. The office manager scheduled another inspection for the following year. Regular maintenance can prevent avoidable failures and extend the useful life of equipment.",
    "A research team visited several villages near the coast to study changes in the natural environment. They recorded observations about water quality, vegetation, and the movement of sand along the beach. Local residents explained how the shoreline had changed over many years. The researchers compared their measurements with earlier maps and photographs. They avoided drawing firm conclusions from a single visit because conditions vary with the seasons. The team returned during different weather conditions to gather additional evidence. Each sample was labeled carefully so that its location could be identified later. The results were discussed with teachers, local officials, and community organizations. The researchers prepared a report describing both the findings and the remaining uncertainties. Their recommendations focused on protecting important habitats while respecting the needs of people who live nearby."
};
}
int main(int argc,char** argv){
    if(argc!=3||std::string_view(argv[1])!="--accept-model-terms")return 2;
    ::umask(0077);
    char temp[]="/tmp/uft-nmt-long-XXXXXX";
    if(!::mkdtemp(temp))return 1;
    try{
        const std::filesystem::path model(argv[2]);
        uft::Storage storage(temp);storage.redirect_caches();
        // Load the exact registered package through the engine first, so
        // the independently inspected tokenizer has passed runtime integrity checks.
        uft::NllbEngine engine(model);
        uft::Request request;
        request.source="en";request.target="id";request.resources.cpu_threads=2;
        request.text="Good morning.";
        const auto short_result=engine.translate(request,{},{});
        require(short_result.error.empty()&&!short_result.cancelled&&!short_result.text.empty(),"Trailing short line failed.");
        sentencepiece::SentencePieceProcessor tokenizer;
        require(tokenizer.Load((model/"sentencepiece.bpe.model").string()).ok(),"Cannot load fixture tokenizer.");
        auto count=[&](std::string_view text){
            std::vector<std::string> pieces;
            require(tokenizer.Encode(std::string(text),&pieces).ok(),"Fixture tokenization failed.");
            std::vector<int> ids;
            require(tokenizer.Encode(std::string(text),&ids).ok()&&ids.size()==pieces.size(),"Integer/string token-count mismatch.");
            return pieces.size();
        };
        std::string body;
        for(auto p:passages){if(!body.empty())body+="  ";body+=p;}
        const auto input_tokens=count(body);
        require(input_tokens>510,"Fixture did not exceed source budget.");
        const auto chunks=uft::segmentation::plan(body,510,count);
        require(chunks.size()>1&&chunks.size()<=8,"Unexpected fixture segmentation.");
        std::string expected=" \t";
        for(const auto& part:chunks){
            require(count(part.text)<=510,"Fixture segment exceeded budget.");
            request.text=part.text;
            const auto translated=engine.translate(request,{},{});
            if(!translated.error.empty())throw std::runtime_error("Independent segment failed: "+translated.error);
            require(!translated.cancelled&&!translated.text.empty()&&uft::quality::valid_utf8(translated.text),"Invalid independent segment result.");
            expected+=translated.text;expected+=part.separator;
        }
        expected+="  \r\n\t"+short_result.text+"  ";
        request.text=" \t"+body+"  \r\n\tGood morning.  ";
        double previous=0.0;
        unsigned updates=0;
        const auto actual=engine.translate(request,{},[&](double fraction){
            require(fraction>=previous&&fraction>=0.0&&fraction<=1.0,"Invalid long-document progress.");
            previous=fraction;++updates;
        });
        if(!actual.error.empty())throw std::runtime_error("Long document failed: "+actual.error);
        require(!actual.cancelled&&actual.text==expected&&uft::quality::valid_utf8(actual.text),"Long document differs from independently translated segments.");
        require(std::any_of(actual.warnings.begin(),actual.warnings.end(),[](const auto& w){return w.starts_with("Long lines were split");}),"Missing context-loss warning.");
        require(previous==1.0&&updates>=chunks.size(),"Missing progress updates.");
        std::stop_source stop;
        const auto cancelled=engine.translate(request,stop.get_token(),[&](double fraction){if(fraction>0.0)stop.request_stop();});
        require(cancelled.cancelled&&cancelled.text.empty()&&cancelled.error.empty(),"Cancellation exposed partial output.");
        engine.unload();
        std::cout<<"nmt_long_source_tokens="<<input_tokens<<"\nnmt_long_chunks="<<chunks.size()
                 <<"\nnmt_long_output_bytes="<<actual.text.size()
                 <<"\nnmt_long_segment_assembly=passed\nnmt_long_cancel=passed\n";
        std::filesystem::remove_all(temp);return 0;
    }catch(const std::exception& e){std::cerr<<"Long-document diagnostic failed: "<<e.what()<<'\n';std::filesystem::remove_all(temp);return 1;}
}
