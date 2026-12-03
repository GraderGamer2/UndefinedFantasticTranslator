#pragma once
#include <string>
#include <string_view>
namespace uft {
struct Detection {
    std::string language, error;
};
// Offline, deliberately conservative. Empty language means abstention.
Detection detect_language(std::string_view text);
}
