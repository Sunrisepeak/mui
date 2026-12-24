// meng.matter:arithmetic — the reference step's sums, the same for the step and for what says one instance's step aloud
// (step.cpp, why.cpp): unsigned 32-bit, saturating.
module meng.matter:arithmetic;

import std;

namespace meng::matter {

inline constexpr std::uint32_t largest = std::numeric_limits<std::uint32_t>::max();
[[nodiscard]] constexpr std::uint32_t saturating_add(std::uint32_t left, std::uint32_t right) noexcept {
    const std::uint32_t sum = left + right;
    return sum < left ? largest : sum;
}
[[nodiscard]] constexpr std::uint32_t saturating_multiply(std::uint32_t left, std::uint32_t right) noexcept {
    const std::uint64_t product = static_cast<std::uint64_t>(left) * right;
    return product > largest ? largest : static_cast<std::uint32_t>(product);
}

}  // namespace meng::matter
