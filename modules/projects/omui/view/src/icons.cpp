// The framework's icons by their names (theme.cppm: Theme::icon): one 24-unit grid, one line, round ends. General ones for
// controls, then what a document is made of. By name, for the search.
module omui.view;

import std;

namespace omui {

namespace {

struct Known {
    std::string_view name, path;
    bool             filled;
};
constexpr std::array<Known, 66> known{{
    {"alert", "M12 4.5L20.5 19H3.5ZM12 10V13.5M12 16.4V16.5", false},
    {"animation", "M15 7A5 5 0 1 0 15 17A5 5 0 1 0 15 7ZM7.5 8C6.5 9.1 6 10.5 6 12C6 13.5 6.5 14.9 7.5 16M4 9.3C3.6 10.1 3.4 11 3.4 12C3.4 13 3.6 13.9 4 14.7", false},
    {"box", "M12 3.8L19.5 7.9V16.1L12 20.2L4.5 16.1V7.9ZM4.5 7.9L12 12L19.5 7.9M12 12V20.2", false},
    {"camera", "M4.5 7.5H14A1.5 1.5 0 0 1 15.5 9V15A1.5 1.5 0 0 1 14 16.5H4.5A1.5 1.5 0 0 1 3 15V9A1.5 1.5 0 0 1 4.5 7.5ZM15.5 11L21 8V16L15.5 13", false},
    {"changes", "M7 4H14L18 8V20H7ZM14 4V8H18M12.5 11V16M10 13.5H15", false},
    {"chat", "M6 5H18A1.5 1.5 0 0 1 19.5 6.5V14.5A1.5 1.5 0 0 1 18 16H11L7 19.5V16H6A1.5 1.5 0 0 1 4.5 14.5V6.5A1.5 1.5 0 0 1 6 5Z", false},
    {"check", "M5 12.5L10 17.5L19 7.5", false},
    {"chevron_down", "M6.5 9.5L12 15L17.5 9.5", false},
    {"chevron_left", "M14.5 6.5L9 12L14.5 17.5", false},
    {"chevron_right", "M9.5 6.5L15 12L9.5 17.5", false},
    {"chevron_up", "M6.5 14.5L12 9L17.5 14.5", false},
    {"clock", "M12 4A8 8 0 1 0 12 20A8 8 0 1 0 12 4ZM12 7.5V12L15 14", false},
    {"close", "M6.5 6.5L17.5 17.5M17.5 6.5L6.5 17.5", false},
    {"cloud", "M7 5.6A1.4 1.4 0 1 0 7 8.4A1.4 1.4 0 1 0 7 5.6ZM14 4.1A1.4 1.4 0 1 0 14 6.9A1.4 1.4 0 1 0 14 4.1ZM18.5 9.6A1.4 1.4 0 1 0 18.5 12.4A1.4 1.4 0 1 0 18.5 9.6ZM11.5 10.1A1.4 1.4 0 1 0 11.5 12.9A1.4 1.4 0 1 0 11.5 10.1ZM5.5 13.6A1.4 1.4 0 1 0 5.5 16.4A1.4 1.4 0 1 0 5.5 13.6ZM16 15.1A1.4 1.4 0 1 0 16 17.9A1.4 1.4 0 1 0 16 15.1ZM10.5 17.1A1.4 1.4 0 1 0 10.5 19.9A1.4 1.4 0 1 0 10.5 17.1Z", true},
    {"code", "M8.5 7.5L4 12L8.5 16.5M15.5 7.5L20 12L15.5 16.5M13.3 5.5L10.7 18.5", false},
    {"command", "M9 9H15V15H9ZM9 9H7A2.5 2.5 0 1 1 9.5 6.5V9M15 9V7A2.5 2.5 0 1 1 17.5 9.5H15M15 15H17A2.5 2.5 0 1 1 14.5 17.5V15M9 15V17A2.5 2.5 0 1 1 6.5 14.5H9", false},
    {"curve", "M6.2 17.8C13.5 17.8 10.5 6.2 17.8 6.2M3.8 16.6H6.2V19H3.8ZM17.8 5H20.2V7.4H17.8Z", false},
    {"cylinder", "M5.5 7C5.5 5.3 8.4 4 12 4C15.6 4 18.5 5.3 18.5 7C18.5 8.7 15.6 10 12 10C8.4 10 5.5 8.7 5.5 7ZM5.5 7V17C5.5 18.7 8.4 20 12 20C15.6 20 18.5 18.7 18.5 17V7", false},
    {"dot", "M12 9A3 3 0 1 0 12 15A3 3 0 1 0 12 9Z", true},
    {"eye", "M2.5 12C5 7.6 8.2 5.5 12 5.5C15.8 5.5 19 7.6 21.5 12C19 16.4 15.8 18.5 12 18.5C8.2 18.5 5 16.4 2.5 12ZM12 9A3 3 0 1 0 12 15A3 3 0 1 0 12 9Z", false},
    {"eye_off", "M6.6 7C4.9 8.2 3.6 9.9 2.5 12C5 16.4 8.2 18.5 12 18.5C13.7 18.5 15.3 18.1 16.7 17.2M10 5.7C10.6 5.6 11.3 5.5 12 5.5C15.8 5.5 19 7.6 21.5 12C20.9 13.1 20.2 14.1 19.4 14.9M4 4L20 20", false},
    {"file", "M7.5 4H13.5L18 8.5V18.5A1.5 1.5 0 0 1 16.5 20H7.5A1.5 1.5 0 0 1 6 18.5V5.5A1.5 1.5 0 0 1 7.5 4ZM13.5 4V8.5H18", false},
    {"film", "M5.5 5H18.5A1 1 0 0 1 19.5 6V18A1 1 0 0 1 18.5 19H5.5A1 1 0 0 1 4.5 18V6A1 1 0 0 1 5.5 5ZM8.5 5V19M15.5 5V19M4.5 9.7H8.5M4.5 14.3H8.5M15.5 9.7H19.5M15.5 14.3H19.5", false},
    {"first", "M5.5 6H7.5V18H5.5ZM18.5 6.6V17.4C18.5 18 17.8 18.4 17.3 18L9.6 12.7C9.1 12.4 9.1 11.6 9.6 11.3L17.3 6C17.8 5.6 18.5 6 18.5 6.6Z", true},
    {"fit", "M4.5 8.5V6A1.5 1.5 0 0 1 6 4.5H8.5M15.5 4.5H18A1.5 1.5 0 0 1 19.5 6V8.5M19.5 15.5V18A1.5 1.5 0 0 1 18 19.5H15.5M8.5 19.5H6A1.5 1.5 0 0 1 4.5 18V15.5", false},
    {"folder", "M4 7.5A1.5 1.5 0 0 1 5.5 6H9.5L11.5 8.5H18.5A1.5 1.5 0 0 1 20 10V17A1.5 1.5 0 0 1 18.5 18.5H5.5A1.5 1.5 0 0 1 4 17Z", false},
    {"formula", "M17 6V5H7.5L13 12L7.5 19H17V18", false},
    {"group", "M4.5 8V6A1.5 1.5 0 0 1 6 4.5H8M16 4.5H18A1.5 1.5 0 0 1 19.5 6V8M19.5 16V18A1.5 1.5 0 0 1 18 19.5H16M8 19.5H6A1.5 1.5 0 0 1 4.5 18V16M8.5 8.5H15.5V15.5H8.5Z", false},
    {"history", "M4.5 12A7.5 7.5 0 1 0 7 6.4M4.5 4.5V8H8M12 8V12L14.8 13.8", false},
    {"info", "M12 4A8 8 0 1 0 12 20A8 8 0 1 0 12 4ZM12 11V16M12 8V8.1", false},
    {"last", "M16.5 6H18.5V18H16.5ZM5.5 6.6V17.4C5.5 18 6.2 18.4 6.7 18L14.4 12.7C14.9 12.4 14.9 11.6 14.4 11.3L6.7 6C6.2 5.6 5.5 6 5.5 6.6Z", true},
    {"light", "M12 8A4 4 0 1 0 12 16A4 4 0 1 0 12 8ZM12 3.5V5M12 19V20.5M3.5 12H5M19 12H20.5M6 6L7 7M17 17L18 18M18 6L17 7M7 17L6 18", false},
    {"list", "M9 6.5H20M9 12H20M9 17.5H20M4.5 6.5V6.6M4.5 12V12.1M4.5 17.5V17.6", false},
    {"lock", "M7 11H17A1.5 1.5 0 0 1 18.5 12.5V18A1.5 1.5 0 0 1 17 19.5H7A1.5 1.5 0 0 1 5.5 18V12.5A1.5 1.5 0 0 1 7 11ZM8.5 11V8A3.5 3.5 0 0 1 15.5 8V11", false},
    {"loop", "M4.5 11.5V10.5A4 4 0 0 1 8.5 6.5H18.5M15.5 3.5L18.5 6.5L15.5 9.5M19.5 12.5V13.5A4 4 0 0 1 15.5 17.5H5.5M8.5 20.5L5.5 17.5L8.5 14.5", false},
    {"material", "M12 4A8 8 0 1 0 12 20A8 8 0 1 0 12 4ZM12 4V20M15 5V19M18 7V17", false},
    {"maximize", "M14 5H19V10M19 5L13.5 10.5M10 19H5V14M5 19L10.5 13.5", false},
    {"menu", "M4.5 7H19.5M4.5 12H19.5M4.5 17H19.5", false},
    {"minus", "M5.5 12H18.5", false},
    {"more", "M6 10.4A1.6 1.6 0 1 0 6 13.6A1.6 1.6 0 1 0 6 10.4ZM12 10.4A1.6 1.6 0 1 0 12 13.6A1.6 1.6 0 1 0 12 10.4ZM18 10.4A1.6 1.6 0 1 0 18 13.6A1.6 1.6 0 1 0 18 10.4Z", true},
    {"parallel", "M5 6.5H15M5 12H19M5 17.5H12", false},
    {"pause", "M7.5 5H9.5A1 1 0 0 1 10.5 6V18A1 1 0 0 1 9.5 19H7.5A1 1 0 0 1 6.5 18V6A1 1 0 0 1 7.5 5ZM14.5 5H16.5A1 1 0 0 1 17.5 6V18A1 1 0 0 1 16.5 19H14.5A1 1 0 0 1 13.5 18V6A1 1 0 0 1 14.5 5Z", true},
    {"people", "M9 5.5A3 3 0 1 0 9 11.5A3 3 0 1 0 9 5.5ZM3.5 19C3.8 16.2 6 14.5 9 14.5C12 14.5 14.2 16.2 14.5 19M15.5 5.9A3 3 0 0 1 15.5 11.1M17 14.7C19 15.2 20.2 16.7 20.5 19", false},
    {"person", "M12 4A2.8 2.8 0 1 0 12 9.6A2.8 2.8 0 1 0 12 4ZM6 20C6 15.6 8.4 13 12 13C15.6 13 18 15.6 18 20", false},
    {"picture", "M6 5H18A1.5 1.5 0 0 1 19.5 6.5V17.5A1.5 1.5 0 0 1 18 19H6A1.5 1.5 0 0 1 4.5 17.5V6.5A1.5 1.5 0 0 1 6 5ZM4.5 16L9 11.5L13 15.5L15 13.5L19.5 18M15.5 8.4V8.5", false},
    {"plane", "M7.5 7H21L16.5 17H3Z", false},
    {"play", "M8 5.4C8 4.7 8.8 4.2 9.4 4.6L19 11.1C19.6 11.5 19.6 12.5 19 12.9L9.4 19.4C8.8 19.8 8 19.3 8 18.6Z", true},
    {"plug", "M9 4V8M15 4V8M6.5 8H17.5V11.5A5.5 5.5 0 0 1 6.5 11.5ZM12 17V20.5", false},
    {"plus", "M12 5.5V18.5M5.5 12H18.5", false},
    {"redo", "M19 9H9.5A4.75 4.75 0 0 0 9.5 18.5H15M15 5L19 9L15 13", false},
    {"restore", "M19 10H14V5M14 10L19.5 4.5M5 14H10V19M10 14L4.5 19.5", false},
    {"search", "M10.5 4.5A6 6 0 1 0 10.5 16.5A6 6 0 1 0 10.5 4.5ZM15 15L19.5 19.5", false},
    {"sequence", "M4 6.5H9M9.5 12H14.5M15 17.5H20M9 6.5V12M14.5 12V17.5", false},
    {"settings", "M4.5 8H12.5M18.5 8H19.5M4.5 16H5.5M11.5 16H19.5M15.5 5.5A2.5 2.5 0 1 0 15.5 10.5A2.5 2.5 0 1 0 15.5 5.5ZM8.5 13.5A2.5 2.5 0 1 0 8.5 18.5A2.5 2.5 0 1 0 8.5 13.5Z", false},
    {"shape", "M9 4.5A5 5 0 1 0 9 14.5A5 5 0 1 0 9 4.5ZM14 10H18.5A1 1 0 0 1 19.5 11V18.5A1 1 0 0 1 18.5 19.5H11A1 1 0 0 1 10 18.5V14.4", false},
    {"sliders", "M7 4.5V9.5M7 14V19.5M12 4.5V6M12 10.5V19.5M17 4.5V12.5M17 17V19.5M4.8 11.8H9.2M9.8 8.2H14.2M14.8 14.8H19.2", false},
    {"sound", "M4 10V14M8 7V17M12 4.5V19.5M16 8V16M20 10.5V13.5", false},
    {"sphere", "M12 4A8 8 0 1 0 12 20A8 8 0 1 0 12 4ZM4 12C4 13.9 7.6 15.2 12 15.2C16.4 15.2 20 13.9 20 12", false},
    {"split_down", "M6 5H18A1.5 1.5 0 0 1 19.5 6.5V17.5A1.5 1.5 0 0 1 18 19H6A1.5 1.5 0 0 1 4.5 17.5V6.5A1.5 1.5 0 0 1 6 5ZM4.5 13H19.5", false},
    {"split_right", "M6 5H18A1.5 1.5 0 0 1 19.5 6.5V17.5A1.5 1.5 0 0 1 18 19H6A1.5 1.5 0 0 1 4.5 17.5V6.5A1.5 1.5 0 0 1 6 5ZM13 5V19", false},
    {"state", "M6 7H13A2 2 0 0 1 15 9V15A2 2 0 0 1 13 17H6A2 2 0 0 1 4 15V9A2 2 0 0 1 6 7ZM15 12H20.5M18 9.5L20.5 12L18 14.5", false},
    {"step", "M12 5.5L18.5 12L12 18.5L5.5 12Z", false},
    {"text", "M5.5 8V5.5H18.5V8M12 5.5V18.5M9.5 18.5H14.5", false},
    {"timeline", "M4.5 7H12M8 12H17M11 17H19.5", false},
    {"undo", "M5 9H14.5A4.75 4.75 0 0 1 14.5 18.5H9M9 5L5 9L9 13", false},
    {"unlock", "M7 11H17A1.5 1.5 0 0 1 18.5 12.5V18A1.5 1.5 0 0 1 17 19.5H7A1.5 1.5 0 0 1 5.5 18V12.5A1.5 1.5 0 0 1 7 11ZM8.5 11V8A3.5 3.5 0 0 1 15.2 6.8", false},
}};
static_assert(std::ranges::is_sorted(known, {}, &Known::name));

constexpr std::array<std::string_view, known.size()> names = [] {
    std::array<std::string_view, known.size()> out;
    std::ranges::transform(known, out.begin(), &Known::name);
    return out;
}();

}  // namespace

bool operator==(const IconStyle&, const IconStyle&) noexcept = default;

std::span<const std::string_view> icon_names() noexcept { return names; }

std::optional<Theme::Icon> Theme::icon(std::string_view name) const {
    if (const auto own = icons.find(name); own != icons.end()) return Icon{own->second.path, own->second.filled, own->second.width};
    const auto found = std::ranges::lower_bound(known, name, {}, &Known::name);
    if (found == known.end() || found->name != name) return std::nullopt;
    return Icon{found->path, found->filled, IconStyle{}.width};
}

}  // namespace omui
