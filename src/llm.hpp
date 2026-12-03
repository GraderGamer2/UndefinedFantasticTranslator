#pragma once
#include "core.hpp"
#include <memory>

namespace uft {
class HyMtEngine final : public Engine {
public:
    explicit HyMtEngine(std::filesystem::path directory);
    ~HyMtEngine() override;
    Capabilities capabilities() const override;
    void load(const std::filesystem::path&, const Resources&, std::stop_token, const Progress&) override;
    void unload() noexcept override;
    Result translate(const Request&, std::stop_token, const Progress&) override;
private:
    struct Impl;
    std::filesystem::path dir_;
    std::unique_ptr<Impl> impl_;
};
}
