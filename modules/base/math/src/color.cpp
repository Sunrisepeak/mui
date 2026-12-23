// The display's curve.
module mlibs.math.api;

import std;

namespace mlibs::math::color {

double linear_of_display(double value) noexcept {
    return value <= 0.04045 ? value / 12.92 : det::pow((value + 0.055) / 1.055, 2.4);
}

double display_of_linear(double light) noexcept {
    return light <= 0.0031308 ? 12.92 * light : 1.055 * det::pow(light, 1.0 / 2.4) - 0.055;
}

float linear_of_byte(std::uint8_t byte) noexcept {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> made{};
        for (std::size_t each = 0; each < made.size(); ++each)
            made[each] = static_cast<float>(linear_of_display(static_cast<double>(each) / 255));
        return made;
    }();
    return table[byte];
}

std::uint8_t byte_of_linear(double light) noexcept {
    if (!(light > 0))
        return 0;
    return static_cast<std::uint8_t>(std::min(display_of_linear(light) * 255.0 + 0.5, 255.0));
}

}  // namespace mlibs::math::color
