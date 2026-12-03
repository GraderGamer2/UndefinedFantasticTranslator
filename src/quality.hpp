#pragma once
#include <string>
#include <string_view>
#include <vector>
namespace uft::quality {
struct Evidence {
    bool placeholders = true, numbers = true, acronyms = true, line_breaks = true;
    bool valid_unicode = true;
    std::vector<std::string> warnings() const;
};
struct Term {
    std::string source, target;
};
using Glossary = std::vector<Term>;
// Each nonempty line is an exact source phrase, " => ", and an expected target phrase.
Glossary parse_glossary(std::string_view text);
void validate_glossary(const Glossary&);
std::vector<std::string> glossary_warnings(std::string_view source, std::string_view candidate, const Glossary&);
Evidence compare(std::string_view source, std::string_view candidate,
                 std::string_view source_language={},std::string_view target_language={});
bool valid_utf8(std::string_view text) noexcept;
// Valid UTF-8 containing at least one non-whitespace Unicode scalar.
bool has_text(std::string_view text) noexcept;
}
