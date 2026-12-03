#pragma once
#include <filesystem>
#include <string>
namespace uft {
// Only non-content preferences. GPU offload deliberately resets on startup.
struct Settings {
    unsigned source = 1, target = 1, mode = 0, threads = 8, quant = 0;
    bool retain = true;
    bool operator==(const Settings&) const = default;
};
Settings load_settings(const std::filesystem::path& root);
void save_settings(const std::filesystem::path& root, const Settings& settings);
}
