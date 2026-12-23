// mlibs.quote — a text as another format holds it: a JSON string, HTML or XML text. The one way each is written.
//
//     out += "\"name\":" + mlibs::quote::json(name);
//     out += "<p title=\"" + mlibs::quote::xml(title) + "\">";
export module mlibs.quote;

import std;

export namespace mlibs::quote {

// A JSON string: quoted, `"` and `\` escaped, a control character as `\n`, `\t` … or `\u00xx`; the rest (UTF-8) as
// it is.
[[nodiscard]] std::string json(std::string_view text);

// Which marks of HTML or XML are written as references: & < > always; the double quote too in an attribute it closes;
// and the single one where either may close it.
enum class Marks : std::uint8_t { text, attribute, either };
[[nodiscard]] std::string xml(std::string_view text, Marks marks = Marks::attribute);
// The same appended to `out`, the runs between the marks whole: what a renderer writes a page with.
void xml(std::string& out, std::string_view text, Marks marks = Marks::attribute);

}  // namespace mlibs::quote
