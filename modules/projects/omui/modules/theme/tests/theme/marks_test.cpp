// Marks as theme data (D-419): a theme's and a style's `marks` change a part field by field, one participant's or a
// role's starts from its part, a style writes back what it read, and every mistake is said where it is.
import std;
import omui.core;
import omui.view;
import omui.theme;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

constexpr std::string_view reviewed = R"({"$format": "style@1", "style": {"reviewed": {"theme": "light", "marks": {
    "label": {"radius": 9999},
    "claim": {"dash": [2, 2], "color": "danger"},
    "pointer:agent:ada": {"hidden": true},
    "pointer@reviewer": {"figure": {"path": "M0 0 L8 0 L4 8 Z", "box": [8, 8], "hot": [4, 8]}}}}}})";

}  // namespace

static UTest cases{"theme.marks", [] {
    "a part changes field by field; one participant's or a role's starts from its part; written back the same"_test = [] {
        theme::Library library;
        (void)library.add(R"({"$format": "theme@1", "theme": {"light": {"dark": false}}})", "light.theme.xdef.json");
        const auto read = theme::read_styles(reviewed, "reviewed.style.xdef.json");
        expect(fatal(read.has_value())) << (read ? std::string() : read.error().front().text());
        const auto again = theme::read_styles(theme::write_style(read->front()), "again.style.xdef.json");
        expect(fatal(again.has_value())) << (again ? std::string() : again.error().front().text());
        expect(eq(theme::write_style(again->front()), theme::write_style(read->front())));
        expect(library.add_styles(reviewed, "reviewed.style.xdef.json").has_value());
        const auto composed = library.compose_style("reviewed");
        expect(fatal(composed.has_value())) << (composed ? std::string() : composed.error().text());
        const Theme& theme = *composed;
        const MarkStyle plain = Theme::light().mark("claim");
        expect(theme.mark("claim").dash == std::vector<float>{2, 2} && theme.mark("claim").color == "danger" && theme.mark("claim").width == plain.width);
        expect(theme.mark("label").radius == 9999.0f);
        expect(theme.mark("pointer", "agent:ada").hidden && !theme.mark("pointer", "agent:bo").hidden);
        const MarkStyle& reviewer = theme.mark("pointer", "agent:bo", "reviewer");
        expect(reviewer.figure.hot == Point{4, 8} && reviewer.figure.box == Size{8, 8} && reviewer.stay == theme.mark("pointer").stay);
    };

    "an unknown part, an unknown key and a path that does not read are said where they are"_test = [] {
        const auto wrong = [](std::string_view marks) {
            const auto read = theme::read_styles(std::format(R"({{"$format": "style@1", "style": {{"x": {{"theme": "light", "marks": {}}}}}}})", marks), "x.style.xdef.json");
            return read ? std::string() : read.error().front().text();
        };
        expect(wrong(R"({"pointer": {"colour": "accent"}})").contains("colour")) << wrong(R"({"pointer": {"colour": "accent"}})");
        expect(wrong(R"({"pointer": {"figure": {"path": "M ?"}}})").contains("path"));
        theme::Library library;
        (void)library.add(R"({"$format": "theme@1", "theme": {"light": {"dark": false}}})", "light.theme.xdef.json");
        expect(library.add_styles(R"({"$format": "style@1", "style": {"y": {"theme": "light", "marks": {"poiner@author": {}}}}})", "y.style.xdef.json").has_value());
        const auto composed = library.compose_style("y");
        expect(!composed && composed.error().text().contains("pointer")) << (composed ? std::string() : composed.error().text());
    };
}};
