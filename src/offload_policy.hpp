#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace uft::offload {
inline constexpr std::uint64_t mib=1024ULL*1024;
inline constexpr int max_layers=16;
// Pinned llama.cpp rejects split-mode NONE with main_gpu=0 and an
// empty device list. CPU-only must explicitly set main_gpu=-1.
// The caller owns the array until synchronous model loading returns.
template<class Params,class Device,class Split>
void configure_single_device(Params& params,std::array<Device,2>& devices,Split split_none,
                             int layers,Device gpu) noexcept {
    params.n_gpu_layers=layers;
    params.split_mode=split_none;
    params.main_gpu=layers>0?0:-1;
    devices={layers>0?gpu:Device{},Device{}};
    params.devices=devices.data();
}
// HY-MT 1.8B has 32 transformer blocks. This is a conservative heuristic,
// not a measured allocation plan: reserve desktop/compute space, estimate
// each offloaded block with a 25% margin, and cap at half the model.
inline int automatic_layers(std::uint64_t model_bytes,std::uint64_t host_available,
                            std::uint64_t gpu_free,std::uint64_t gpu_total) noexcept {
    if(!model_bytes||!host_available||!gpu_free||!gpu_total||gpu_free>gpu_total)return 0;
    // The integrated GPU shares host memory. Do not sum these budgets.
    if(host_available<=model_bytes||host_available-model_bytes<3072*mib)return 0;
    const auto budget=std::min(gpu_free,host_available-model_bytes);
    constexpr auto reserve=1536*mib;
    if(budget<=reserve)return 0;
    // Overflow-safe ceil(model_bytes / 32) then 25% margin.
    const auto layer=model_bytes/32+(model_bytes%32!=0);
    const auto estimate=layer+layer/4+(layer%4!=0);
    const auto count=std::min<std::uint64_t>((budget-reserve)/estimate,max_layers);
    // Avoid a marginal 1–3 layer offload with little expected benefit.
    return static_cast<int>(count/4*4);
}
inline bool target_device(std::string_view name,std::string_view description,bool integrated) noexcept {
    if(!integrated||!name.starts_with("Vulkan"))return false;
    return description.find("680m")!=std::string_view::npos||description.find("rembrandt")!=std::string_view::npos;
}
enum class LoadFailure { unknown, backend, allocation, file, architecture, vocabulary, tensor };
inline LoadFailure classify(std::string_view message) noexcept {
    const auto has=[&](std::string_view needle){return message.find(needle)!=std::string_view::npos;};
    if(has("error loading model vocabulary")||has("unknown pre-tokenizer"))return LoadFailure::vocabulary;
    if(has("error loading model architecture")||has("unknown model architecture")||has("error loading model hyperparameters"))return LoadFailure::architecture;
    if(has("wrong shape")||has("missing tensor")||(has("tensor")&&has("not found"))||has("wrong number of tensors"))return LoadFailure::tensor;
    if(has("failed to allocate")||has("out of memory")||has("OutOfDeviceMemory")||has("OutOfHostMemory")||has("cannot allocate"))return LoadFailure::allocation;
    if(has("no backends are loaded")||has("no CPU backend")||has("failed to initialize backend")||has("invalid value for main_gpu"))return LoadFailure::backend;
    if(has("unexpectedly reached end of file")||has("invalid magic")||has("failed to open")||has("failed to read"))return LoadFailure::file;
    return LoadFailure::unknown;
}
inline std::string_view explanation(LoadFailure f) noexcept {
    switch(f){
        case LoadFailure::backend:return "Inference backend initialization failed.";
        case LoadFailure::allocation:return "Model memory allocation failed; close other memory-intensive apps or select a smaller installed quantization.";
        case LoadFailure::file:return "The runtime could not read or parse the verified GGUF file.";
        case LoadFailure::architecture:return "The runtime rejected the model architecture or hyperparameters.";
        case LoadFailure::vocabulary:return "The runtime rejected the model vocabulary or tokenizer.";
        case LoadFailure::tensor:return "The runtime rejected a model tensor or tensor shape.";
        default:return "The runtime returned a model-loading failure without a recognized cause.";
    }
}
}
