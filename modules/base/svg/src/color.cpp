// Colours as CSS writes them: the 148 names of CSS Color 4, #hex in four lengths, rgb() and rgba(),
// hsl() and hsla(), transparent.
module mlibs.svg;

import std;
import mlibs.geom;
import mlibs.ascii;

namespace mlibs::svg {

namespace {

float clamped(double value) {
    return static_cast<float>(std::clamp(value, 0.0, 1.0));
}

// The arguments of rgb(…) or hsl(…): numbers or percentages, separated by commas, spaces or a
// slash before the alpha; each as (value, was a percentage).
std::optional<std::vector<std::pair<double, bool>>> arguments(std::string_view text) {
    std::vector<std::pair<double, bool>> out;
    text = mlibs::ascii::trimmed(text, " \t\n\r");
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
        text = mlibs::ascii::trimmed(text, " \t\n\r");
        if (!text.empty() && (text.front() == ',' || text.front() == '/')) {
            text.remove_prefix(1);
            text = mlibs::ascii::trimmed(text, " \t\n\r");
        }
    }
    return out;
}

}  // namespace

std::optional<geom::Color> parse_color(std::string_view text) {
    text = mlibs::ascii::trimmed(text, " \t\n\r");
    if (text.empty())
        return std::nullopt;
    if (text.front() == '#')
        return geom::Color::parse(text);
    const std::string lower = mlibs::ascii::lower(text);
    if (lower == "transparent")
        return geom::Color::transparent();
    if (const auto named = geom::css_color(lower))
        return geom::Color::hex(*named);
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
