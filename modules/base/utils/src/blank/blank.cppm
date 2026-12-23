// mlibs.blank — a text without the blanks at its ends, the one implementation: space, tab, line feed and carriage
// return, XML's and JSON's whitespace. What is left is a view into the text given.
//
//     mlibs::blank::trimmed("  a b\n");  // → "a b"
export module mlibs.blank;

import std;

export namespace mlibs::blank {

[[nodiscard]] constexpr std::string_view trimmed(std::string_view text) noexcept {
    constexpr std::string_view blanks = " \t\n\r";
    const std::size_t first = text.find_first_not_of(blanks);
    if (first == std::string_view::npos) return text.substr(text.size());
    return text.substr(first, text.find_last_not_of(blanks) - first + 1);
}

}  // namespace mlibs::blank
