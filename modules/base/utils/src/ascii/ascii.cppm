// mlibs.ascii — the ASCII of a text, once for the whole repository: what a character is, lower case, comparing
// without case, trimming and hex digits. A byte above 127 is none of these and passes through as it is (UTF-8 stays
// whole); Unicode's own rules are mlibs.unicode's. No locale is read.
//
//     const std::string_view value = mlibs::ascii::trimmed(line.substr(colon + 1));
//     if (mlibs::ascii::equal_ignoring_case(name, "content-type")) …
export module mlibs.ascii;

import std;

export namespace mlibs::ascii {

// Space, tab, line feed, vertical tab, form feed, carriage return.
[[nodiscard]] constexpr bool space(char c) noexcept { return c == ' ' || (c >= '\t' && c <= '\r'); }
[[nodiscard]] constexpr bool digit(char c) noexcept { return c >= '0' && c <= '9'; }
[[nodiscard]] constexpr bool letter(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
[[nodiscard]] constexpr char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
[[nodiscard]] std::string lower(std::string_view text);
[[nodiscard]] constexpr bool equal_ignoring_case(std::string_view one, std::string_view other) noexcept {
    return one.size() == other.size() && std::ranges::equal(one, other, {}, [](char c) { return lower(c); }, [](char c) { return lower(c); });
}

// A letter, a digit or `_`.
[[nodiscard]] constexpr bool word(char c) noexcept {
    return letter(c) || digit(c) || c == '_';
}
// A name as C writes one: words of them, not starting with a digit.
[[nodiscard]] constexpr bool identifier(std::string_view text) noexcept {
    return !text.empty() && !digit(text.front()) && std::ranges::all_of(text, word);
}
// A lower-case name: a letter first, then lower-case letters, digits and `_`.
[[nodiscard]] constexpr bool snake_name(std::string_view text) noexcept {
    return !text.empty() && text.front() >= 'a' && text.front() <= 'z' &&
           std::ranges::all_of(text, [](char c) { return word(c) && !(c >= 'A' && c <= 'Z'); });
}

// A name written in snake case: "TextBox" and "text-box" are text_box.
[[nodiscard]] constexpr std::string snake_case(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c >= 'A' && c <= 'Z') {
            if (i > 0 && text[i - 1] != '_' && text[i - 1] != '-') out += '_';
            out += lower(c);
        } else {
            out += c == '-' ? '_' : c;
        }
    }
    return out;
}

// Without the characters of `blank` at either end; the ones `space` tells when none are named.
[[nodiscard]] constexpr std::string_view trimmed(std::string_view text, std::string_view blank = " \t\n\v\f\r") noexcept {
    const auto first = text.find_first_not_of(blank);
    if (first == std::string_view::npos) return text.substr(text.size());
    return text.substr(first, text.find_last_not_of(blank) + 1 - first);
}

// A hex digit's value; -1 for any other character.
[[nodiscard]] constexpr int hex_value(char c) noexcept {
    if (digit(c)) return c - '0';
    const char small = lower(c);
    return small >= 'a' && small <= 'f' ? small - 'a' + 10 : -1;
}

}  // namespace mlibs::ascii
