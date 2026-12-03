#pragma once
#include <array>
#include <cstdint>
#include <string_view>
namespace uft::evaluation {
// Corpus chrF2: case-sensitive Unicode scalar n-grams, order 1..6,
// no whitespace, effective order, beta=2, one reference per segment.
class Chrf {
    struct Counts { std::uint64_t hypothesis=0, reference=0, matched=0; };
    std::array<Counts,6> counts_{};
    std::uint64_t segments_=0;
public:
    void add(std::string_view hypothesis,std::string_view reference);
    double score() const noexcept;
    std::uint64_t segments() const noexcept { return segments_; }
};
}
