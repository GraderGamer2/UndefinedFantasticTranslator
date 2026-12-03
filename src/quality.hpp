#pragma once
#include <string>
#include <string_view>
#include <vector>
namespace uft::quality {
struct Evidence {
    bool placeholders = true, numbers = true, acronyms = true, line_breaks = true;
    std::vector<std::string> warnings() const;
};
Evidence compare(std::string_view source, std::string_view candidate);
}
