#pragma once
#include <filesystem>
#include <string>
#include <string_view>
namespace uft {
// Only non-content preferences. LLM acceleration defaults to Automatic at startup; CPU-only override is session-local.
struct Settings {
    unsigned source = 1, target = 1, mode = 0, threads = 8, quant = 0;
    bool retain = true;
    unsigned nmt_model = 0; // NLLB=0, experimental Marian en->id=1.
    bool operator==(const Settings&) const = default;
};
Settings load_settings(const std::filesystem::path& root);
void save_settings(const std::filesystem::path& root, const Settings& settings);
// Explicit, bounded language-pair-specific dictionary I/O. Empty text clears the saved dictionary.
std::string load_dictionary(const std::filesystem::path& root,std::string_view source,std::string_view target);
void save_dictionary(const std::filesystem::path& root,std::string_view source,std::string_view target,std::string_view text);
}
