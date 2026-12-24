// The neutral theme as a program carries it: light and dark over the default pack's, the scheme between them, what is
// written on it read, its greys without a hue.
import std;
import mlibs.math;
import omui.core;
import omui.view;
import omui.theme;
import omui.theme.compact;
import omui.theme.default_theme;
import omui.theme.neutral;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

double luminance(Color color) {
    const auto linear = [](float channel) { return mlibs::math::color::linear_of_display(static_cast<double>(channel)); };
    return 0.2126 * linear(color.r) + 0.7152 * linear(color.g) + 0.0722 * linear(color.b);
}
// WCAG's contrast of two opaque colours.
double contrast(Color one, Color other) {
    const auto [dark, light] = std::minmax(luminance(one), luminance(other));
    return (light + 0.05) / (dark + 0.05);
}

}  // namespace

static UTest cases{"theme.neutral", [] {
    "greys without a hue; the text read on every surface; the accent told from them; dense under compact"_test = [] {
        for (auto add : {themes::add_default, themes::add_compact, themes::add_neutral}) {
            const auto added = add();
            expect(fatal(added.has_value())) << (added ? std::string() : added.error().front().text());
        }
        for (const std::string name : {"neutral_light", "neutral_dark"}) {
            const auto theme = theme::library().compose(std::vector<std::string>{name, "compact"});
            expect(fatal(theme.has_value())) << (theme ? std::string() : theme.error().text());
            expect(eq(theme->dark, name == "neutral_dark") && eq(theme->density, 0.8f) && eq(theme->text_style("body").size, 13.0f));
            for (const std::string_view grey : {"background", "surface", "surface_variant", "surface_pressed", "border", "border_strong", "text", "text_muted", "text_disabled", "bar", "track", "ghost"}) {
                const Color color = theme->color(grey);
                expect(le(std::max({color.r, color.g, color.b}) - std::min({color.r, color.g, color.b}), 8.5f / 255)) << name << grey;
            }
            for (const std::string_view under : {"surface", "surface_variant", "background"}) {
                expect(ge(contrast(theme->color("text"), theme->color(under)), 7.0)) << name << "text on" << under;
                expect(ge(contrast(theme->color("text_muted"), theme->color(under)), 4.5)) << name << "text_muted on" << under;
                expect(ge(contrast(theme->color("ghost"), theme->color(under)), 4.5)) << name << "ghost on" << under;
                expect(ge(contrast(theme->color("accent"), theme->color(under)), 4.5)) << name << "accent on" << under;
            }
            expect(ge(contrast(theme->color("accent"), theme->color("accent_subtle")), 4.5)) << name << "a chosen row";
            expect(ge(contrast(theme->color("on_accent"), theme->color("accent")), 4.5)) << name << "a primary button";
        }
    };

    "the scheme: light or dark as the person prefers, dense both ways"_test = [] {
        for (auto add : {themes::add_default, themes::add_compact, themes::add_neutral}) expect(add().has_value());
        Runtime rt;
        const std::vector<std::string> layers{"neutral", "compact"};
        expect(fatal(theme::apply(rt, layers).has_value()));
        expect(!rt.theme().dark && rt.theme().density == 0.8f);
        rt.set_dark_preferred(true);
        expect(rt.theme().dark && rt.theme().density == 0.8f && rt.theme().name == "neutral+compact") << rt.theme().name;
    };
}};
