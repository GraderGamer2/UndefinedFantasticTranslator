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
    bool auto_gpu_failed_=false; // Session-only; avoid repeatedly retrying a failing driver.
    Result translate_once(const Request&,std::stop_token,const Progress&,bool& retry_cpu);
};
}
