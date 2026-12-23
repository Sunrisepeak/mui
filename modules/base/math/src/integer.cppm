// Integer arithmetic of mlibs.math, exact by construction.
export module mlibs.math.api:integer;

import std;

export namespace mlibs::math {

// ⌊a / b⌋, b ≠ 0 (C++ division truncates toward zero).
[[nodiscard]] constexpr std::int64_t floor_div(std::int64_t a, std::int64_t b) noexcept {
    const std::int64_t q = a / b;
    return a % b != 0 && (a < 0) != (b < 0) ? q - 1 : q;
}

}  // namespace mlibs::math
