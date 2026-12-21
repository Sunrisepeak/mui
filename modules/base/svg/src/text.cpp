// A <text> as data: its characters after SVG's white-space handling, the spans each element holds,
// each character's position attributes. Shaping is the caller's (D-377).
module mlibs.svg;

import std;
import mlibs.geom;

namespace mlibs::svg {

namespace {

// UTF-8 to code points (pugixml gives UTF-8; a malformed byte becomes U+FFFD).
std::u32string code_points(std::string_view text) {
    std::u32string out;
    for (std::size_t at = 0; at < text.size();) {
        const auto lead = static_cast<unsigned char>(text[at]);
        const int length = lead < 0x80         ? 1
                           : (lead >> 5) == 6  ? 2
                           : (lead >> 4) == 14 ? 3
                           : (lead >> 3) == 30 ? 4
                                               : 0;
        if (length == 0 || at + static_cast<std::size_t>(length) > text.size()) {
            out += U'\uFFFD';
            ++at;
            continue;
        }
        char32_t point = length == 1   ? lead
                         : length == 2 ? lead & 0x1f
                         : length == 3 ? lead & 0x0f
                                       : lead & 0x07;
        bool valid = true;
        for (int index = 1; index < length; ++index) {
            const auto next =
                static_cast<unsigned char>(text[at + static_cast<std::size_t>(index)]);
            valid = valid && (next >> 6) == 2;
            point = (point << 6) | (next & 0x3f);
        }
        out += valid ? point : U'\uFFFD';
        at += valid ? static_cast<std::size_t>(length) : 1;
    }
    return out;
}

bool preserves(const Document& document, std::size_t at) {
    for (std::size_t up = at; up != none; up = document.elements[up].parent)
        if (const auto space = document.elements[up].attribute("xml:space"))
            return *space == "preserve";
    return false;
}

bool holds_text(Kind kind) {
    return kind == Kind::text || kind == Kind::tspan || kind == Kind::text_path || kind == Kind::a;
}

struct Builder {
    const Document& document;
    Text& out;
    bool last_space = true;  // at the start, a leading space is dropped
    std::vector<std::pair<std::size_t, std::pair<std::size_t, std::size_t>>>
        ranges;  // element → [first, end)

    void characters(std::size_t holder, std::string_view text, std::size_t path,
                    const Length& offset) {
        const bool preserve = preserves(document, holder);
        std::u32string added;
        for (char32_t point : code_points(text)) {
            if (point == U'\n' || point == U'\r') {
                if (!preserve)
                    continue;  // default: newlines removed
                point = U' ';
            }
            if (point == U'\t')
                point = U' ';
            if (!preserve && point == U' ' && last_space)
                continue;  // collapsed
            last_space = point == U' ';
            added += point;
        }
        if (added.empty())
            return;
        const std::size_t first = out.characters.size();
        out.characters += added;
        if (!out.spans.empty() && out.spans.back().element == holder &&
            out.spans.back().first + out.spans.back().count == first)
            out.spans.back().count += added.size();
        else
            out.spans.push_back({holder, first, added.size(), path, offset});
    }

    void walk(std::size_t holder, std::size_t path, const Length& offset) {
        const Element& element = document.elements[holder];
        if (!document.style(holder).display)
            return;
        const std::size_t first = out.characters.size();
        std::size_t own_path = path;
        Length own_offset = offset;
        if (element.kind == Kind::text_path) {
            if (const auto href = element.attribute("href"); href && href->starts_with('#'))
                own_path = document.find(href->substr(1));
            if (const auto written = element.attribute("startOffset"))
                own_offset = parse_length(*written).value_or(Length{});
        }
        if (element.content.empty()) {
            for (const std::size_t child : element.children)
                if (holds_text(document.elements[child].kind))
                    walk(child, own_path, own_offset);
        } else {
            for (const auto& piece : element.content) {
                if (piece.child == std::numeric_limits<std::size_t>::max())
                    characters(holder, piece.characters, own_path, own_offset);
                else if (holds_text(document.elements[piece.child].kind))
                    walk(piece.child, own_path, own_offset);
            }
        }
        ranges.push_back({holder, {first, out.characters.size()}});
    }
};

std::vector<std::string_view> items(std::string_view text) {
    std::vector<std::string_view> out;
    while (!text.empty()) {
        while (!text.empty() &&
               (text.front() == ' ' || text.front() == ',' || text.front() == '\t' ||
                text.front() == '\n' || text.front() == '\r'))
            text.remove_prefix(1);
        std::size_t end = 0;
        while (end < text.size() && text[end] != ' ' && text[end] != ',' && text[end] != '\t' &&
               text[end] != '\n' && text[end] != '\r')
            ++end;
        if (end > 0)
            out.push_back(text.substr(0, end));
        text.remove_prefix(end);
    }
    return out;
}

}  // namespace

std::optional<Text> Document::text(std::size_t at) const {
    if (elements[at].kind != Kind::text)
        return std::nullopt;
    Text out;
    out.element = at;
    Builder builder{*this, out};
    builder.walk(at, none, {});
    // Default white space: a trailing space dropped (the leading ones were never kept).
    if (!preserves(*this, at) && !out.characters.empty() && out.characters.back() == U' ') {
        out.characters.pop_back();
        for (auto span = out.spans.rbegin(); span != out.spans.rend(); ++span)
            if (span->count > 0 && span->first + span->count > out.characters.size()) {
                --span->count;
                break;
            }
        std::erase_if(out.spans, [](const TextSpan& span) { return span.count == 0; });
        for (auto& [element, range] : builder.ranges)
            range.second = std::min(range.second, out.characters.size());
    }
    const std::size_t count = out.characters.size();
    out.x.assign(count, std::nullopt);
    out.y.assign(count, std::nullopt);
    out.dx.assign(count, 0);
    out.dy.assign(count, 0);
    out.rotate.assign(count, 0);
    // Each element's lists over its own characters, ancestors first, so that a descendant's win.
    std::ranges::sort(builder.ranges, [&](const auto& left, const auto& right) {
        return left.first < right.first;  // document order: an ancestor's index is smaller
    });
    for (const auto& [element, range] : builder.ranges) {
        const auto [first, end] = range;
        const auto assign = [&](std::string_view name, char axis, auto&& store) {
            const auto written = elements[element].attribute(name);
            if (!written)
                return;
            const auto values = items(*written);
            for (std::size_t index = 0; index < values.size() && first + index < end; ++index)
                if (const auto length = parse_length(values[index]))
                    store(first + index, user_units(*length, element, axis));
        };
        assign("x", 'x', [&](std::size_t character, double value) { out.x[character] = value; });
        assign("y", 'y', [&](std::size_t character, double value) { out.y[character] = value; });
        assign("dx", 'x', [&](std::size_t character, double value) { out.dx[character] = value; });
        assign("dy", 'y', [&](std::size_t character, double value) { out.dy[character] = value; });
        if (const auto written = elements[element].attribute("rotate")) {
            const auto values = items(*written);
            std::vector<double> angles;
            for (const auto value : values) {
                std::string_view rest = value;
                if (const auto number = take_number(rest))
                    angles.push_back(*number);
            }
            // The last angle for the characters after the list, within this element.
            for (std::size_t character = first; character < end && !angles.empty(); ++character) {
                out.rotate[character] = angles[std::min(character - first, angles.size() - 1)];
            }
        }
    }
    if (const auto written = elements[at].attribute("textLength"))
        if (const auto length = parse_length(*written))
            out.text_length = user_units(*length, at, 'x');
    out.spacing_and_glyphs = elements[at].attribute("lengthAdjust") ==
                             std::optional<std::string_view>("spacingAndGlyphs");
    return out;
}

}  // namespace mlibs::svg
