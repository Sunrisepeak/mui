// mlibs.geom.api:combine — the four ways two shapes are combined, in the plane and in space: one set of names for outlines
// (the feature `outline`), regions and solids (the feature `boolean`).
export module mlibs.geom.api:combine;

import std;

export namespace mlibs::geom {

enum class Combine : std::uint8_t {
    unite,      // what is in either
    subtract,   // what is in the first and not in the second
    intersect,  // what is in both
    exclude,    // what is in one and not both
};
inline constexpr std::array<std::string_view, 4> combine_names{"unite", "subtract", "intersect", "exclude"};  // by the values
[[nodiscard]] constexpr std::string_view name_of(Combine how) noexcept { return combine_names[static_cast<std::size_t>(how) % combine_names.size()]; }
[[nodiscard]] constexpr std::optional<Combine> combine_named(std::string_view name) noexcept {
    for (std::size_t which = 0; which < combine_names.size(); ++which)
        if (combine_names[which] == name) return static_cast<Combine>(which);
    return std::nullopt;
}

}  // namespace mlibs::geom
