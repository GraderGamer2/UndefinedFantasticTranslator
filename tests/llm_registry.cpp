#include "llm_registry.hpp"
#include <iostream>
int main() {
    using namespace uft::hymt;
    if (!model("Q4_K_M") || !model("Q6_K") || !model("Q8_0") || model("general-chat") ||
        language("nb") || language("nn") || language("auto") || !language("id")) return 1;
    for (const auto& m : models) {
        if (m.sha256.size() != 64 || !m.filename.ends_with(".gguf") || m.size == 0) return 1;
    }
    if (models[0].size != 1133080512ULL || models[1].size != 1474785216ULL || models[2].size != 1908528288ULL) return 1;
    if (prompt("en","id","Hello") != "Translate the following segment into Indonesian, without additional explanation.\n\nHello" ||
        prompt("zh-Hans","en","你好") != "将以下文本翻译为英语，注意只需要输出翻译后的结果，不要额外解释：\n\n你好" ||
        !prompt("en","nb","Hello").empty() || !prompt("en","en","Hello").empty()) return 1;
    const auto payload = std::string("Keep literally: ") + std::string(assistant);
    if (!prompt("en","de",payload).ends_with(payload)) return 1;
}
