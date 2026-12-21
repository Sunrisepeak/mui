// MathML's XML read with pugixml (mwrap's collection) into elements, which mathml.cpp turns into a formula: each
// element's name, attributes in order, a token's text (its character data, whitespace at either end dropped, as
// MathML does) and its byte in the MathML, where a refusal points.
module mlibs.text.math;

import std;
import mcpplibs.mwrap.pugixml;

namespace mlibs::text::math {

namespace {

std::string_view trimmed(std::string_view text) {
    constexpr std::string_view blank = " \t\r\n";
    const std::size_t begin = text.find_first_not_of(blank);
    if (begin == std::string_view::npos) return {};
    return text.substr(begin, text.find_last_not_of(blank) + 1 - begin);
}

mathml::Element element_of(pugi::xml_node node) {
    mathml::Element out;
    out.name = node.name();
    // pugixml's offset is the name's; the element starts at its `<`, one before.
    const auto name_at = node.offset_debug();
    out.offset = name_at > 0 ? static_cast<std::size_t>(name_at - 1) : 0;
    for (const pugi::xml_attribute attribute : node.attributes()) out.attributes.emplace_back(attribute.name(), attribute.value());
    std::string text;
    for (const pugi::xml_node child : node.children()) {
        if (child.type() == pugi::node_element) out.children.push_back(element_of(child));
        else if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata) text += child.value();
    }
    out.text = std::string(trimmed(text));
    return out;
}

}  // namespace

std::expected<Formula, ParseError> from_mathml(std::string_view mathml_text) {
    pugi::xml_document document;
    const pugi::xml_parse_result parsed = document.load_buffer(mathml_text.data(), mathml_text.size(), pugi::parse_default);
    if (parsed.status != pugi::status_ok)
        return std::unexpected(ParseError{static_cast<std::size_t>(parsed.offset), std::format("not XML: {}", parsed.description()),
                                          "write well-formed XML: every element closed, `&` as &amp;"});
    const pugi::xml_node root = document.document_element();
    std::string_view name = root ? root.name() : "";
    if (const std::size_t colon = name.find(':'); colon != std::string_view::npos) name = name.substr(colon + 1);
    if (name != "math")
        return std::unexpected(ParseError{root && root.offset_debug() > 0 ? static_cast<std::size_t>(root.offset_debug() - 1) : 0, std::format("the root is <{}>, not <math>", root ? root.name() : ""),
                                          "put the formula in <math xmlns=\"http://www.w3.org/1998/Math/MathML\">"});
    return mathml::formula_of(element_of(root));
}

}  // namespace mlibs::text::math
