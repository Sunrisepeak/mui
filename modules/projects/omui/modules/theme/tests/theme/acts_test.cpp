// How acts are shown as theme data (D-435): a theme's, a style's and an overlay's `acts` are put over the framework's
// table — an entry whole, `travel` field by field —, a style writes back what it read, and every mistake is said where
// it is.
import std;
import omui.core;
import omui.view;
import omui.theme;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

constexpr std::string_view light = R"({"$format": "theme@1", "theme": {"light": {"dark": false}}})";

constexpr std::string_view quiet = R"({"$format": "style@1", "style": {"quiet": {"theme": "light", "acts": {
    "travel": {"trail": "both", "lasts": 0.4},
    "look": "none",
    "set": {"hand": "press", "pieces": [{"draw": "underline", "play": "write_in", "lasts": 0.3}]},
    "set@reviewer": {"pieces": ["corners"]},
    "align.*": {"pieces": [{"draw": "M0 .5 H1", "play": "write_in", "color": "accent"}]}}}}})";

}  // namespace

static UTest cases{"theme.acts", [] {
    "an entry is written whole, the way field by field; the rest stay the framework's; written back the same"_test = [] {
        theme::Library library;
        (void)library.add(light, "light.theme.xdef.json");
        const auto read = theme::read_styles(quiet, "quiet.style.xdef.json");
        expect(fatal(read.has_value())) << (read ? std::string() : read.error().front().text());
        const auto again = theme::read_styles(theme::write_style(read->front()), "again.style.xdef.json");
        expect(fatal(again.has_value())) << (again ? std::string() : again.error().front().text());
        expect(eq(theme::write_style(again->front()), theme::write_style(read->front())));
        expect(library.add_styles(quiet, "quiet.style.xdef.json").has_value());
        const auto composed = library.compose_style("quiet");
        expect(fatal(composed.has_value())) << (composed ? std::string() : composed.error().text());
        const Theme& theme = *composed;
        const Theme  plain = Theme::light();
        expect(theme.travel.trail == "both" && theme.travel.lasts == 0.4f && theme.travel.bend == plain.travel.bend && theme.travel.most == plain.travel.most);
        expect(theme.act("look").hidden && !plain.act("look").hidden);
        expect(fatal(eq(theme.act("set").pieces.size(), std::size_t{1})));
        expect(theme.act("set").pieces.front().draw == "underline" && theme.act("set").pieces.front().stays == 0.0);
        expect(theme.act("set", "document.set", "agent:bo", "reviewer").pieces.front().draw == "corners");
        expect(theme.act("set", "align.run").pieces.front().color == "accent") << "an operation's own before its kind's";
        expect(theme.act("insert") == plain.act("insert") && theme.act("undo") == plain.act("undo"));
    };

    "an overlay changes one act over any theme; another put over it changes what it names alone"_test = [] {
        const auto over = [](Theme base, std::string_view table) {
            const auto read = theme::read_overlay(std::format(R"({{"acts": {}}})", table), "over");
            expect(fatal(read.has_value())) << (read ? std::string() : read.error().front().text());
            auto put = theme::overlaid(std::move(base), *read);
            expect(fatal(put.has_value())) << (put ? std::string() : put.error().text());
            return std::move(*put);
        };
        const Theme first = over(Theme::light(), R"({"travel": {"trail": "none"}, "say": "none"})");
        expect(first.travel.trail == "none" && first.act("say").hidden && !first.act("set").hidden);
        const Theme second = over(first, R"({"travel": {"most": 0.3}, "set": "none"})");
        expect(second.travel.trail == "none" && second.travel.most == 0.3f && second.act("say").hidden && second.act("set").hidden);
    };

    "a theme's acts may draw the icons it brings, or those of a theme it is composed with; a name no one brings is said then"_test = [] {
        theme::Library library;
        expect(library.add(light, "light.theme.xdef.json").has_value());
        const auto style = [](std::string_view name, std::string_view icons, std::string_view draw) {
            return std::format(R"({{"$format": "style@1", "style": {{"{}": {{"theme": "light", {}"acts": {{"set": {{"pieces": [{{"draw": "{}"}}]}}}}}}}}}})", name, icons, draw);
        };
        const auto own = library.add_styles(style("own", R"("icons": {"sparkle": "M8 5l11 7l-11 7Z"}, )", "icon:sparkle"), "own.style.xdef.json");
        expect(fatal(own.has_value())) << (own ? std::string() : own.error().front().text());
        const auto composed = library.compose_style("own");
        expect(fatal(composed.has_value())) << (composed ? std::string() : composed.error().text());
        expect(composed->act("set").pieces.front().draw == "icon:sparkle");
        expect(library.add_styles(style("none", "", "icon:nowhere"), "none.style.xdef.json").has_value());
        const auto unnamed = library.compose_style("none");
        expect(!unnamed.has_value() && unnamed.error().text().contains("nowhere"));
    };

    "a kind that is none, a recipe that is none, a key that is none: each where it is"_test = [] {
        const auto wrong = [](std::string_view acts) {
            const auto read = theme::read_styles(std::format(R"({{"$format": "style@1", "style": {{"x": {{"theme": "light", "acts": {}}}}}}})", acts), "x.style.xdef.json");
            return read ? std::string() : read.error().front().text();
        };
        const std::string kind = wrong(R"({"sett": {"hand": "press"}})");
        expect(kind.contains("sett") && kind.contains("/acts/sett") && kind.contains("insert")) << kind;
        const std::string play = wrong(R"({"set": {"pieces": [{"draw": "frame", "play": "wobbel"}]}})");
        expect(play.contains("wobbel") && play.contains("/acts/set/pieces/0/play") && play.contains("flash")) << play;
        const std::string drawn = wrong(R"({"set": {"pieces": [{"draw": "square"}]}})");
        expect(drawn.contains("square") && drawn.contains("underline")) << drawn;
        const std::string key = wrong(R"({"travel": {"speed": 2}})");
        expect(key.contains("speed") && key.contains("/acts/travel/speed") && key.contains("least")) << key;
        const std::string whole = wrong(R"(["set"])");
        expect(whole.contains("/acts")) << whole;
    };
}};
