// Colours as CSS writes them: the 148 names of CSS Color 4, #hex in four lengths, rgb() and rgba(),
// hsl() and hsla(), transparent.
module mlibs.svg;

import std;
import mlibs.geom;

namespace mlibs::svg {

namespace {

constexpr std::array<std::pair<std::string_view, std::uint32_t>, 148> named{{
    {"aliceblue", 0xf0f8ff},
    {"antiquewhite", 0xfaebd7},
    {"aqua", 0x00ffff},
    {"aquamarine", 0x7fffd4},
    {"azure", 0xf0ffff},
    {"beige", 0xf5f5dc},
    {"bisque", 0xffe4c4},
    {"black", 0x000000},
    {"blanchedalmond", 0xffebcd},
    {"blue", 0x0000ff},
    {"blueviolet", 0x8a2be2},
    {"brown", 0xa52a2a},
    {"burlywood", 0xdeb887},
    {"cadetblue", 0x5f9ea0},
    {"chartreuse", 0x7fff00},
    {"chocolate", 0xd2691e},
    {"coral", 0xff7f50},
    {"cornflowerblue", 0x6495ed},
    {"cornsilk", 0xfff8dc},
    {"crimson", 0xdc143c},
    {"cyan", 0x00ffff},
    {"darkblue", 0x00008b},
    {"darkcyan", 0x008b8b},
    {"darkgoldenrod", 0xb8860b},
    {"darkgray", 0xa9a9a9},
    {"darkgreen", 0x006400},
    {"darkgrey", 0xa9a9a9},
    {"darkkhaki", 0xbdb76b},
    {"darkmagenta", 0x8b008b},
    {"darkolivegreen", 0x556b2f},
    {"darkorange", 0xff8c00},
    {"darkorchid", 0x9932cc},
    {"darkred", 0x8b0000},
    {"darksalmon", 0xe9967a},
    {"darkseagreen", 0x8fbc8f},
    {"darkslateblue", 0x483d8b},
    {"darkslategray", 0x2f4f4f},
    {"darkslategrey", 0x2f4f4f},
    {"darkturquoise", 0x00ced1},
    {"darkviolet", 0x9400d3},
    {"deeppink", 0xff1493},
    {"deepskyblue", 0x00bfff},
    {"dimgray", 0x696969},
    {"dimgrey", 0x696969},
    {"dodgerblue", 0x1e90ff},
    {"firebrick", 0xb22222},
    {"floralwhite", 0xfffaf0},
    {"forestgreen", 0x228b22},
    {"fuchsia", 0xff00ff},
    {"gainsboro", 0xdcdcdc},
    {"ghostwhite", 0xf8f8ff},
    {"gold", 0xffd700},
    {"goldenrod", 0xdaa520},
    {"gray", 0x808080},
    {"green", 0x008000},
    {"greenyellow", 0xadff2f},
    {"grey", 0x808080},
    {"honeydew", 0xf0fff0},
    {"hotpink", 0xff69b4},
    {"indianred", 0xcd5c5c},
    {"indigo", 0x4b0082},
    {"ivory", 0xfffff0},
    {"khaki", 0xf0e68c},
    {"lavender", 0xe6e6fa},
    {"lavenderblush", 0xfff0f5},
    {"lawngreen", 0x7cfc00},
    {"lemonchiffon", 0xfffacd},
    {"lightblue", 0xadd8e6},
    {"lightcoral", 0xf08080},
    {"lightcyan", 0xe0ffff},
    {"lightgoldenrodyellow", 0xfafad2},
    {"lightgray", 0xd3d3d3},
    {"lightgreen", 0x90ee90},
    {"lightgrey", 0xd3d3d3},
    {"lightpink", 0xffb6c1},
    {"lightsalmon", 0xffa07a},
    {"lightseagreen", 0x20b2aa},
    {"lightskyblue", 0x87cefa},
    {"lightslategray", 0x778899},
    {"lightslategrey", 0x778899},
    {"lightsteelblue", 0xb0c4de},
    {"lightyellow", 0xffffe0},
    {"lime", 0x00ff00},
    {"limegreen", 0x32cd32},
    {"linen", 0xfaf0e6},
    {"magenta", 0xff00ff},
    {"maroon", 0x800000},
    {"mediumaquamarine", 0x66cdaa},
    {"mediumblue", 0x0000cd},
    {"mediumorchid", 0xba55d3},
    {"mediumpurple", 0x9370db},
    {"mediumseagreen", 0x3cb371},
    {"mediumslateblue", 0x7b68ee},
    {"mediumspringgreen", 0x00fa9a},
    {"mediumturquoise", 0x48d1cc},
    {"mediumvioletred", 0xc71585},
    {"midnightblue", 0x191970},
    {"mintcream", 0xf5fffa},
    {"mistyrose", 0xffe4e1},
    {"moccasin", 0xffe4b5},
    {"navajowhite", 0xffdead},
    {"navy", 0x000080},
    {"oldlace", 0xfdf5e6},
    {"olive", 0x808000},
    {"olivedrab", 0x6b8e23},
    {"orange", 0xffa500},
    {"orangered", 0xff4500},
    {"orchid", 0xda70d6},
    {"palegoldenrod", 0xeee8aa},
    {"palegreen", 0x98fb98},
    {"paleturquoise", 0xafeeee},
    {"palevioletred", 0xdb7093},
    {"papayawhip", 0xffefd5},
    {"peachpuff", 0xffdab9},
    {"peru", 0xcd853f},
    {"pink", 0xffc0cb},
    {"plum", 0xdda0dd},
    {"powderblue", 0xb0e0e6},
    {"purple", 0x800080},
    {"rebeccapurple", 0x663399},
    {"red", 0xff0000},
    {"rosybrown", 0xbc8f8f},
    {"royalblue", 0x4169e1},
    {"saddlebrown", 0x8b4513},
    {"salmon", 0xfa8072},
    {"sandybrown", 0xf4a460},
    {"seagreen", 0x2e8b57},
    {"seashell", 0xfff5ee},
    {"sienna", 0xa0522d},
    {"silver", 0xc0c0c0},
    {"skyblue", 0x87ceeb},
    {"slateblue", 0x6a5acd},
    {"slategray", 0x708090},
    {"slategrey", 0x708090},
    {"snow", 0xfffafa},
    {"springgreen", 0x00ff7f},
    {"steelblue", 0x4682b4},
    {"tan", 0xd2b48c},
    {"teal", 0x008080},
    {"thistle", 0xd8bfd8},
    {"tomato", 0xff6347},
    {"turquoise", 0x40e0d0},
    {"violet", 0xee82ee},
    {"wheat", 0xf5deb3},
    {"white", 0xffffff},
    {"whitesmoke", 0xf5f5f5},
    {"yellow", 0xffff00},
    {"yellowgreen", 0x9acd32},
}};

std::string lowered(std::string_view text) {
    std::string out(text);
    for (char& letter : out)
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return out;
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' ||
                             text.front() == '\r'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\n' ||
                             text.back() == '\r'))
        text.remove_suffix(1);
    return text;
}

float clamped(double value) {
    return static_cast<float>(std::clamp(value, 0.0, 1.0));
}

// The arguments of rgb(…) or hsl(…): numbers or percentages, separated by commas, spaces or a
// slash before the alpha; each as (value, was a percentage).
std::optional<std::vector<std::pair<double, bool>>> arguments(std::string_view text) {
    std::vector<std::pair<double, bool>> out;
    text = trimmed(text);
    while (!text.empty()) {
        const auto value = take_number(text);
        if (!value)
            return std::nullopt;
        bool percent = false;
        if (!text.empty() && text.front() == '%') {
            percent = true;
            text.remove_prefix(1);
        } else if (text.starts_with("deg")) {
            text.remove_prefix(3);
        }
        out.emplace_back(*value, percent);
        text = trimmed(text);
        if (!text.empty() && (text.front() == ',' || text.front() == '/')) {
            text.remove_prefix(1);
            text = trimmed(text);
        }
    }
    return out;
}

}  // namespace

std::optional<geom::Color> parse_color(std::string_view text) {
    text = trimmed(text);
    if (text.empty())
        return std::nullopt;
    if (text.front() == '#')
        return geom::Color::parse(text);
    const std::string lower = lowered(text);
    if (lower == "transparent")
        return geom::Color::transparent();
    const auto found = std::ranges::lower_bound(named, std::string_view(lower), {},
                                                [](const auto& entry) { return entry.first; });
    if (found != named.end() && found->first == lower)
        return geom::Color::hex(found->second);
    const std::size_t open = lower.find('(');
    if (open == std::string::npos || lower.back() != ')')
        return std::nullopt;
    const std::string_view function = std::string_view(lower).substr(0, open);
    const auto values =
        arguments(std::string_view(lower).substr(open + 1, lower.size() - open - 2));
    if (!values || (values->size() != 3 && values->size() != 4))
        return std::nullopt;
    const auto& given = *values;
    const float alpha =
        given.size() == 4 ? clamped(given[3].second ? given[3].first / 100 : given[3].first) : 1.0f;
    if (function == "rgb" || function == "rgba") {
        // CSS Color 4's legacy syntax (commas): the three channels all numbers or all percentages.
        if (lower.contains(',') &&
            (given[0].second != given[1].second || given[1].second != given[2].second))
            return std::nullopt;
        const auto channel = [](const std::pair<double, bool>& value) {
            return clamped(value.second ? value.first / 100 : value.first / 255);
        };
        return geom::Color{channel(given[0]), channel(given[1]), channel(given[2]), alpha};
    }
    if (function == "hsl" || function == "hsla") {
        double hue = std::fmod(given[0].first, 360.0);
        if (hue < 0)
            hue += 360;
        const double saturation = std::clamp(given[1].first / 100, 0.0, 1.0),
                     lightness = std::clamp(given[2].first / 100, 0.0, 1.0);
        // CSS Color 4's conversion.
        const auto channel = [&](double offset) {
            const double turn = std::fmod(offset + hue / 30, 12.0);
            const double amount = saturation * std::min(lightness, 1 - lightness);
            return clamped(lightness -
                           amount * std::max(-1.0, std::min({turn - 3, 9 - turn, 1.0})));
        };
        return geom::Color{channel(0), channel(8), channel(4), alpha};
    }
    return std::nullopt;
}

}  // namespace mlibs::svg
