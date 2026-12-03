#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace uft::hymt {
struct Model { std::string_view quant, filename, sha256; std::uintmax_t size; };
inline constexpr std::string_view revision = "0d49e6cb9e01f6c0896186fc3c6f261cac94f9dd";
inline constexpr std::array models{
    Model{"Q4_K_M", "HY-MT1.5-1.8B-Q4_K_M.gguf", "4383ac0c3c8e476de98ff979c2a3f069f8c4fb385e7860cf2d28da896cc477c7", 1133080512ULL},
    Model{"Q6_K", "HY-MT1.5-1.8B-Q6_K.gguf", "c3819200ab9a79cb29b9a05ce8920e2eb01ae7ce520094fc5b57356494f3c641", 1474785216ULL},
    Model{"Q8_0", "HY-MT1.5-1.8B-Q8_0.gguf", "6789b06d0902f2f5312c0e1703d56ccbddfcfb6c653d22519b7c720f7db9a98e", 1908528288ULL}
};
struct Language { std::string_view code, english, chinese; };
inline constexpr std::array languages{
    Language{"en","English","英语"}, Language{"id","Indonesian","印尼语"},
    Language{"ja","Japanese","日语"}, Language{"de","German","德语"},
    Language{"zh-Hans","Chinese","中文"}, Language{"ko","Korean","韩语"},
    Language{"ar","Arabic","阿拉伯语"}, Language{"fr","French","法语"},
    Language{"es","Spanish","西班牙语"}
};
inline const Model* model(std::string_view quant) {
    for (const auto& item : models) if (item.quant == quant) return &item;
    return nullptr;
}
inline const Language* language(std::string_view code) {
    for (const auto& item : languages) if (item.code == code) return &item;
    return nullptr;
}
// These are model-specific special tokens, not user-controllable template text.
inline constexpr std::string_view bos = "<｜hy_begin▁of▁sentence｜>";
inline constexpr std::string_view user = "<｜hy_User｜>";
inline constexpr std::string_view assistant = "<｜hy_Assistant｜>";
inline std::string prompt(std::string_view source, std::string_view target, std::string_view text) {
    const auto* to = language(target);
    if (!language(source) || !to || source == target) return {};
    std::string result;
    if (source == "zh-Hans" || target == "zh-Hans") {
        result = "将以下文本翻译为";
        result += to->chinese;
        result += "，注意只需要输出翻译后的结果，不要额外解释：\n\n";
    } else {
        result = "Translate the following segment into ";
        result += to->english;
        result += ", without additional explanation.\n\n";
    }
    result += text;
    return result;
}
}
