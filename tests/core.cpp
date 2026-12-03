#include "core.hpp"
#include <chrono>
#include <cstdlib>
#include <future>
#include <iostream>
#include <stdexcept>
#include <unistd.h>
using namespace uft;
using namespace std::chrono_literals;
void check(bool b) { if (!b) throw std::runtime_error("Test assertion failed"); }
struct TestEngine : Engine {
    std::promise<void> entered;
    Capabilities capabilities() const override { return {}; }
    void load(const std::filesystem::path&, const Resources&, std::stop_token, const Progress&) override {}
    void unload() noexcept override {}
    Result translate(const Request&, std::stop_token stop, const Progress&) override {
        entered.set_value();
        std::mutex m; std::unique_lock lock(m); std::condition_variable_any cv;
        cv.wait(lock, stop, [] { return false; });
        Result r; r.cancelled = true; return r;
    }
};
struct ResidencyEngine : Engine {
    bool resident = false;
    unsigned calls = 0;
    ResidencyEngine* other = nullptr;
    Capabilities capabilities() const override { return {}; }
    void load(const std::filesystem::path&, const Resources&, std::stop_token, const Progress&) override { resident = true; }
    void unload() noexcept override { resident = false; }
    Result translate(const Request&, std::stop_token, const Progress&) override {
        check(other && !other->resident);
        resident = true;
        ++calls;
        Result r; r.text = "test-only"; return r;
    }
};
int main() {
    char temp[] = "/tmp/uft-test-XXXXXX";
    if (!mkdtemp(temp)) return 1;
    try {
        Storage s(temp); s.redirect_caches();
        check(s.root().filename() == ".UndefinedFantasticTranslation");
        check(std::filesystem::is_directory(s.root() / "Models/NMT"));
        check(std::filesystem::path(std::getenv("XDG_CACHE_HOME")) == s.root() / "Cache");
        std::filesystem::remove(s.root() / "Shaders");
        std::filesystem::create_directory_symlink(temp, s.root() / "Shaders");
        bool rejected = false;
        try { Storage unsafe(temp); } catch (const std::runtime_error&) { rejected = true; }
        check(rejected);
        Controller empty;
        Request r; r.text = "こんにちは"; r.source = "ja"; r.target = "en";
        check(!empty.translate(r).error.empty());
        r.mode = Mode::hybrid; check(!empty.translate(r).error.empty()); r.mode = Mode::nmt;
        std::stop_source stop; stop.request_stop(); check(empty.translate(r, stop.get_token()).cancelled);
        ResidencyEngine nmt, llm;
        nmt.other = &llm; llm.other = &nmt;
        Controller dual(&nmt, &llm);
        check(dual.translate(r).error.empty() && nmt.resident && !llm.resident);
        r.mode = Mode::llm;
        check(dual.translate(r).error.empty() && llm.resident && !nmt.resident);
        r.mode = Mode::hybrid;
        check(!dual.translate(r).error.empty() && llm.resident && !nmt.resident);
        r.mode = Mode::nmt;
        check(dual.translate(r).error.empty() && nmt.resident && !llm.resident);
        check(nmt.calls == 2 && llm.calls == 1);
        dual.release_models();
        check(!nmt.resident && !llm.resident);
        dual.release_models();
        empty.release_models();
        TestEngine engine; Controller c(&engine);
        std::promise<Result> done; auto result = done.get_future(); auto entered = engine.entered.get_future();
        Worker w(c);
        check(w.submit(r, [&](Result x) { done.set_value(std::move(x)); }));
        check(entered.wait_for(2s) == std::future_status::ready);
        check(!w.submit(r, [](Result) {})); w.cancel();
        check(result.wait_for(2s) == std::future_status::ready); check(result.get().cancelled);
        std::promise<Result> custom_done;
        auto custom_result = custom_done.get_future();
        check(w.submit_operation([](std::stop_token token) {
            check(!token.stop_requested());
            Result r; r.text = "custom job"; return r;
        }, [&](Result value){ custom_done.set_value(std::move(value)); }));
        check(custom_result.wait_for(2s) == std::future_status::ready);
        check(custom_result.get().text == "custom job");
        check(!w.submit_operation({}, [](Result){}));
        // Cancellation after an operation's commit point must preserve success.
        std::promise<void> committed,finish;
        auto committed_future=committed.get_future(),finish_future=finish.get_future();
        std::promise<Result> committed_result;
        auto final_result=committed_result.get_future();
        check(w.submit_operation([&](std::stop_token){
            committed.set_value();finish_future.wait();
            Result x;x.text="committed";return x;
        },[&](Result x){committed_result.set_value(std::move(x));}));
        const bool reached=committed_future.wait_for(2s)==std::future_status::ready;
        w.cancel();finish.set_value();
        check(reached&&final_result.wait_for(2s)==std::future_status::ready);
        const auto outcome=final_result.get();
        check(!outcome.cancelled&&outcome.text=="committed");
        r.mode=static_cast<Mode>(99);check(!dual.translate(r).error.empty());
        std::filesystem::remove_all(temp);
    } catch (const std::exception& e) { std::filesystem::remove_all(temp); std::cerr << e.what() << '\n'; return 1; }
}
