// Exercise the pinned native loader without downloading any model weights.
#include "offload_policy.hpp"
#include <llama.h>
#include <ggml-backend.h>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <unistd.h>

struct Observation {
    std::atomic<bool> invalid_gpu{false};
    std::atomic<bool> file_attempt{false};
};
int main(){
    if(::setenv("GGML_DISABLE_VULKAN","1",1)!=0)return 1;
    char directory[]="/tmp/uft-llm-device-XXXXXX";
    if(!::mkdtemp(directory))return 1;
    const auto missing=std::filesystem::path(directory)/"missing.gguf";
    Observation observed;
    llama_log_set([](ggml_log_level level,const char* message,void* data){
        if(level!=GGML_LOG_LEVEL_ERROR||!message)return;
        auto& seen=*static_cast<Observation*>(data);
        const std::string_view text=message;
        if(text.find("invalid value for main_gpu")!=text.npos)seen.invalid_gpu=true;
        if(text.find("failed to open")!=text.npos||text.find("failed to load model from")!=text.npos)seen.file_attempt=true;
    },&observed);
    llama_backend_init();
    int status=1;
    if(ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU)){
        auto params=llama_model_default_params();
        std::array<ggml_backend_dev_t,2> devices{};
        uft::offload::configure_single_device(params,devices,LLAMA_SPLIT_MODE_NONE,0,ggml_backend_dev_t{});
        // Reproduce the old rejection, then prove the production helper
        // passes the device-selection stage and reaches file loading.
        params.main_gpu=0;
        auto* old=llama_model_load_from_file(missing.c_str(),params);
        const bool reproduced=!old&&observed.invalid_gpu&&!observed.file_attempt;
        if(old)llama_model_free(old);
        observed.invalid_gpu=false;observed.file_attempt=false;
        uft::offload::configure_single_device(params,devices,LLAMA_SPLIT_MODE_NONE,0,ggml_backend_dev_t{});
        auto* corrected=llama_model_load_from_file(missing.c_str(),params);
        const bool fixed=!corrected&&!observed.invalid_gpu&&observed.file_attempt;
        if(corrected)llama_model_free(corrected);
        if(reproduced&&fixed){std::cout<<"llm_cpu_device_selection_regression=passed\n";status=0;}
    }
    llama_backend_free();
    // Clear the callback's stack pointer before exiting.
    llama_log_set([](ggml_log_level,const char*,void*){},nullptr);
    std::filesystem::remove_all(directory);
    return status;
}
