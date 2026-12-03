#include "llm.hpp"
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <unistd.h>
int main(int argc, char** argv) {
    char tmp[] = "/tmp/uft-llm-test-XXXXXX";
    if (!mkdtemp(tmp)) return 1;
    const auto cleanup = [&]{ std::filesystem::remove_all(tmp); };
    try {
        uft::Storage storage(tmp);
        storage.redirect_caches();
        const auto dir = argc == 2 ? std::filesystem::path(argv[1]) : storage.root() / "Models/LLM";
        uft::HyMtEngine engine(dir);
        uft::Request r;
        r.text = "Good morning."; r.source = "en"; r.target = "id";
        r.mode = uft::Mode::llm; r.resources.cpu_threads = 2; r.resources.retain_model = false;
        auto res = engine.translate(r, {}, {});
        bool ok;
        if (argc == 2) {
            ok = res.error.empty() && !res.cancelled && !res.text.empty() && res.text != r.text;
            if (!ok) std::cerr << res.error << '\n';
        } else {
            ok = !res.error.empty() && res.text.empty();
            std::ofstream(dir / "HY-MT1.5-1.8B-Q4_K_M.gguf") << "Not a model";
            res = engine.translate(r, {}, {});
            ok = ok && res.error.find("size") != std::string::npos;
            r.target = "nb";
            ok = ok && !engine.translate(r, {}, {}).error.empty();
            r.target = "id"; r.resources.llm_quant = "arbitrary";
            ok = ok && !engine.translate(r, {}, {}).error.empty();
            r.resources.llm_quant="Q4_K_M";r.text.assign(128*1024+1,'a');
            ok=ok&&!engine.translate(r,{},{}).error.empty();
            r.text="Good morning.";std::stop_source stop;stop.request_stop();
            ok=ok&&engine.translate(r,stop.get_token(),{}).cancelled;
        }
        engine.unload(); cleanup();
        return ok ? 0 : 1;
    } catch (...) { cleanup(); return 1; }
}
