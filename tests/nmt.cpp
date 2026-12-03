#include "nmt.hpp"
#include <cstdlib>
#include <iostream>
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
        engine.unload(); cleanup();
        return valid ? 0 : 1;
    } catch (...) { cleanup(); return 1; }
}
