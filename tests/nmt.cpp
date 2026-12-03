#include "nmt.hpp"
#include <cstdlib>
#include <iostream>
#include <chrono>
#include <thread>
#include <sys/resource.h>
#include <unistd.h>
int main(int argc, char** argv) {
    char tmp[] = "/tmp/uft-nmt-test-XXXXXX";
    if (!mkdtemp(tmp)) return 1;
    const auto cleanup = [&]{ std::filesystem::remove_all(tmp); };
    try {
        uft::Storage storage(tmp);
        storage.redirect_caches();
        uft::NllbEngine engine(argc == 2 ? std::filesystem::path(argv[1]) : storage.root() / "missing");
        uft::Request r;
        r.text = "Hello world!\n\nGood morning.";
        r.source = "en"; r.target = "de"; r.resources.cpu_threads = 2;
        auto result = engine.translate(r, {}, {});
        bool valid;
        if (argc == 2) {
            valid = result.error.empty() && !result.cancelled && !result.text.empty()
                    && result.text != r.text && result.text.find("\n\n") != std::string::npos;
            if (!valid) std::cerr << "NMT smoke failed: " << result.error << '\n';
            if(valid) {
                r.text="Hello world!";
                const auto one=engine.translate(r,{},{});
                r.text="  Hello world!\r\nHello world!\n\tHello world!  ";
                const auto many=engine.translate(r,{},{});
                valid=one.error.empty()&&!one.text.empty()&&many.error.empty()&&
                    many.text=="  "+one.text+"\r\n"+one.text+"\n\t"+one.text+"  ";
                if(valid){
                    r.text="\u3000Hello world!\u00a0\u0085\u2002\u202f\u2028Hello world!\u2029\tHello world!\u205f";
                    const auto unicode=engine.translate(r,{},{});
                    valid=unicode.error.empty()&&!unicode.cancelled&&
                        unicode.text=="\u3000"+one.text+"\u00a0\u0085\u2002\u202f\u2028"+one.text+"\u2029\t"+one.text+"\u205f";
                    if(valid)std::cout<<"nmt_unicode_line_and_space_preservation=passed\n";
                    else std::cerr<<"NMT Unicode formatting smoke failed.\n";
                }
            }
            // Smoke checks inference and paragraph boundaries, not semantic quality.
            if (valid) {
                r.source = "ja"; r.target = "en"; r.text = "おはようございます。";
                result = engine.translate(r, {}, {});
                valid = result.error.empty() && !result.text.empty() && result.text != r.text;
            }
        } else {
            valid = !result.error.empty() && result.text.empty();
            r.source = "auto";
            valid = valid && !engine.translate(r, {}, {}).error.empty();
        }
#ifdef UFT_TEST_AUTO_DETECTION
        if(argc==2 && valid){
            uft::Controller controller(&engine);
            r.source="auto";r.target="id";
            r.text="This is a simple English paragraph about the weather. The sun is shining today, and we are going for a walk through the park before having lunch with our friends.";
            const auto detected=controller.translate(r);
            valid=detected.error.empty()&&!detected.text.empty()&&
                  !detected.warnings.empty()&&detected.warnings.front().starts_with("Automatically detected source: en.");
            if(!valid)std::cerr<<"Auto-source NMT smoke failed: "<<detected.error<<'\n';
        }
#endif
        if(argc==2 && valid) {
            r.source="en";r.target="id";r.text.clear();
            // An over-budget line with no safe sentence boundary must fail
            // without returning a truncated or partially translated string.
            for(unsigned i=0;i<800;++i)r.text+="word ";
            const auto oversized=engine.translate(r,{},{});
            valid=!oversized.error.empty()&&oversized.text.empty();
            if(!valid)std::cerr<<"Over-budget unbreakable line was not rejected.\n";
        }
        if(argc==2 && valid) {
            r.source="en";r.target="id";r.text="Good morning.";
            std::stop_source final_stop;
            const auto interrupted=engine.translate(r,final_stop.get_token(),[&](double f){
                if(f>=1.0)final_stop.request_stop();
            });
            valid=interrupted.cancelled&&interrupted.text.empty()&&interrupted.error.empty();
            if(!valid)std::cerr<<"NMT final-progress cancellation was ignored.\n";
        }
        if(argc==2 && valid) {
            // Diagnostic only: process CPU time during a quiet retained-model interval.
            // No timing threshold for shared CI and no app-runtime timer.
            struct rusage before{},after{};
            if(::getrusage(RUSAGE_SELF,&before)==0){
                const auto start=std::chrono::steady_clock::now();
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                if(::getrusage(RUSAGE_SELF,&after)==0){
                    const auto us=[](const timeval& t){return 1000000LL*t.tv_sec+t.tv_usec;};
                    const auto cpu=us(after.ru_utime)+us(after.ru_stime)-us(before.ru_utime)-us(before.ru_stime);
                    const auto wall=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
                    std::cout<<"nmt_retained_idle_wall_us="<<wall<<"\nnmt_retained_idle_cpu_us="<<cpu<<'\n';
                }
            }
        }
        engine.unload(); cleanup();
        return valid ? 0 : 1;
    } catch (...) { cleanup(); return 1; }
}
