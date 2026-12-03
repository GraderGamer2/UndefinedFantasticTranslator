#pragma once
// Development-only candidate, NOT an approved runtime registry entry.
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
namespace uft::gemma_candidate {
inline constexpr std::string_view repo="mradermacher/translategemma-4b-it-GGUF";
inline constexpr std::string_view revision="b89d835d2f2b802f50f3a30f1f963c7c43de4723";
inline constexpr std::string_view filename="translategemma-4b-it.Q4_K_M.gguf";
inline constexpr std::string_view sha256="81200d03e843d2ec1ece6eeafe7d13cb6e5211e1fcd336ade55790b683a08330";
inline constexpr std::uintmax_t size=2489909760ULL;
inline constexpr std::string_view original_revision="10042cb0e6e7fdce748996a71dc3dc432a4e0c89";
inline constexpr std::string_view bos="<bos>", start="<start_of_turn>", end="<end_of_turn>";
struct Case {std::string_view source,target,text,reference;};
inline constexpr std::array cases{
    Case{"en","id","Good morning.","Selamat pagi."},
    Case{"id","en","Saya membeli tiga buku.","I bought three books."},
    Case{"en","de","The train leaves at 08:30.","Der Zug fährt um 08:30 Uhr ab."},
    Case{"ja","en","明日は雨が降るでしょう。","It will probably rain tomorrow."}
};
inline std::string_view name(std::string_view code){
    if(code=="en")return "English";
    if(code=="id")return "Indonesian";
    if(code=="de")return "German";
    if(code=="ja")return "Japanese";
    throw std::invalid_argument("Unsupported candidate fixture language.");
}
// Reconstruct text-only template from the public template reproduction in
// llama.cpp issue #19295; original authorized processor parity is required.
// Fixture strings are fixed, not arbitrary user input. No generic chat.
inline std::string body(const Case& c){
    if(c.source==c.target||c.text.empty()||c.text.find('<')!=std::string_view::npos)
        throw std::invalid_argument("Unsafe or invalid candidate fixture.");
    const auto from=name(c.source),to=name(c.target);
    std::string p="user\nYou are a professional ";
    p+=from;p+=" (";p+=c.source;p+=") to ";p+=to;p+=" (";p+=c.target;
    p+=") translator. Your goal is to accurately convey the meaning and nuances of the original ";
    p+=from;p+=" text while adhering to ";p+=to;p+=" grammar, vocabulary, and cultural sensitivities.\n";
    p+="Produce only the ";p+=to;p+=" translation, without any additional explanations or commentary. Please translate the following ";
    p+=from;p+=" text into ";p+=to;p+=":\n\n\n";p+=c.text;
    return p;
}
inline std::string rendered(const Case& c){
    std::string p(bos);p+=start;p+=body(c);p+=end;p+='\n';p+=start;p+="model\n";return p;
}
}
