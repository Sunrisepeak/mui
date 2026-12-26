module mlibs.quote;

import std;

namespace mlibs::quote {

std::string json(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 2);
    out += '"';
    for (const char here : text) {
        switch (here) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(here) < 0x20) {
                    constexpr std::string_view digits = "0123456789abcdef";
                    out += "\\u00";
                    out += digits[static_cast<unsigned char>(here) >> 4];
                    out += digits[static_cast<unsigned char>(here) & 0xF];
                } else {
                    out += here;
                }
        }
    }
    out += '"';
    return out;
}

namespace {

// The bytes that may be marks, by byte: a table read, not a search of a set a character.
constexpr auto may_be_mark = [] {
    std::array<bool, 256> marks{};
    for (const char mark : {'&', '<', '>', '"', '\''}) marks[static_cast<unsigned char>(mark)] = true;
    return marks;
}();

}  // namespace

std::string xml(std::string_view text, Marks marks) {
    std::string out;
    out.reserve(text.size());
    xml(out, text, marks);
    return out;
}

void xml(std::string& out, std::string_view text, Marks marks) {
    std::size_t from = 0;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (!may_be_mark[static_cast<unsigned char>(text[at])]) continue;
        const char here = text[at];
        std::string_view written;
        if (here == '&') written = "&amp;";
        else if (here == '<') written = "&lt;";
        else if (here == '>') written = "&gt;";
        else if (here == '"' && marks != Marks::text) written = "&quot;";
        else if (here == '\'' && marks == Marks::either) written = "&apos;";
        else continue;
        out.append(text.substr(from, at - from));
        out.append(written);
        from = at + 1;
    }
    out.append(text.substr(from));
}

}  // namespace mlibs::quote
