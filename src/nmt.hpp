#pragma once
#include "core.hpp"
#include <memory>

namespace uft {
// Initial, deliberately restricted NLLB-200 CT2 adapter. All engine operations
// are serialized on the translation worker; no inference is performed at startup.
class NllbEngine final : public Engine {
public:
    explicit NllbEngine(std::filesystem::path model_dir,std::filesystem::path marian_dir={});
    ~NllbEngine() override;
    Capabilities capabilities() const override;
    void load(const std::filesystem::path&, const Resources&, std::stop_token, const Progress&) override;
    void unload() noexcept override;
    Result translate(const Request&, std::stop_token, const Progress&) override;
private:
    struct Impl;
    std::filesystem::path path_,marian_path_;
    std::unique_ptr<Impl> impl_;
};
}
