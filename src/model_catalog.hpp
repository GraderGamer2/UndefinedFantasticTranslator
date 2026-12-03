#pragma once
#include "llm_registry.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace uft::catalog {
struct Asset { const char* name; std::uintmax_t size; const char* sha; };
inline constexpr std::array nllb_assets{
    Asset{"model.bin", 619704329, "ca3362e6e81906c0cf9c33bd6917674222c71d69617d0afb18507ce0b6c2e2e8"},
    Asset{"sentencepiece.bpe.model", 4852054, "14bb8dfb35c0ffdea7bc01e56cea38b9e3d5efcdcb9c251d6b40538e1aab555a"},
    Asset{"shared_vocabulary.json", 5921176, "af53bfd0e6f726209e7325e45b87ab3b14e5856f7d42d7b9be91de3287c45267"},
    Asset{"config.json", 223, "8f6496adfc930cbfecbe8281112197705c488fab47d34b4829b06d7f478909af"}
};
inline constexpr std::string_view nllb_repo = "osa911/nllb-200-distilled-600M-ct2-int8";
inline constexpr std::string_view nllb_rev = "46858753dbaf8eb5e21bb6f0037c3b90851e090a";
inline constexpr std::string_view nllb_dir = "nllb-200-distilled-600M-ct2-int8";
inline constexpr std::string_view hymt_repo = "tencent/HY-MT1.5-1.8B-GGUF";
inline constexpr std::array labels{
    "NLLB-200 600M INT8 (630 MB; noncommercial)",
    "HY-MT1.5 1.8B Q4_K_M (1.13 GB; territorial license)",
    "HY-MT1.5 1.8B Q6_K (1.47 GB; territorial license)",
    "HY-MT1.5 1.8B Q8_0 (1.91 GB; territorial license)"
};
inline constexpr std::array<const char*,5> dropdown{labels[0],labels[1],labels[2],labels[3],nullptr};
inline bool valid(std::size_t index) { return index < labels.size(); }
inline std::filesystem::path installed(const std::filesystem::path& root, std::size_t index) {
    if (!valid(index)) return {};
    if (index == 0) return root / "Models/NMT" / nllb_dir;
    return root / "Models/LLM" / hymt::models[index-1].filename;
}
}
