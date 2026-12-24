// A style's icons (theme.cppm: Theme::icon): the framework's by name, each path data that draws within its 24-unit
// square; a theme's own over them and beside them.
import std;
import mlibs.geom;
import omui.view;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

static UTest cases{"view.icons", [] {
    "every name once, in order; each drawn within its square"_test = [] {
        const Theme theme = Theme::light();
        const auto names = icon_names();
        expect(ge(names.size(), std::size_t{60}));
        expect(std::ranges::is_sorted(names) && std::ranges::adjacent_find(names) == names.end()) << "found by a search";
        for (const std::string_view name : names) {
            const auto icon = theme.icon(name);
            expect(fatal(icon.has_value())) << name;
            const auto path = mlibs::geom::parse_path_data(icon->path);
            expect(fatal(path.has_value() && !path->verbs.empty())) << name;
            mlibs::geom::PathPolylines drawn;
            mlibs::geom::flatten_path(path->view(), mlibs::geom::Affine{}, drawn);
            const auto [left, right] = std::ranges::minmax(drawn.points, {}, &mlibs::geom::Point::x);
            const auto [top, bottom] = std::ranges::minmax(drawn.points, {}, &mlibs::geom::Point::y);
            const float line = icon->filled ? 0 : icon->width / 2;
            expect(ge(left.x - line, 0.0f) && ge(top.y - line, 0.0f) && le(right.x + line, 24.0f) && le(bottom.y + line, 24.0f))
                << std::format("{}: {} {} {} {}", name, left.x, top.y, right.x, bottom.y);
            expect(ge(std::max(right.x - left.x, bottom.y - top.y), name == "dot" ? 6.0f : 9.0f)) << name << "is not lost in its square";
        }
    };

    "a theme's own in place of one, and beside them; a name that is none: none; all of them described"_test = [] {
        Theme theme = Theme::light();
        const std::string framework(theme.icon("play")->path);
        theme.icons["play"] = {.path = "M6 4H18V20H6Z", .filled = true};
        theme.icons["wave"] = {.path = "M3 12C7 4 17 20 21 12", .width = 2};
        expect(theme.icon("play")->path != framework && theme.icon("play")->filled);
        expect(theme.icon("wave")->width == 2.0f && !theme.icon("wave")->filled);
        expect(!theme.icon("wavee").has_value() && !theme.icon("").has_value());
        const Value described = theme.describe();
        const Value* icons = described.get("icons");
        expect(fatal(icons && icons->list()));
        expect(eq(icons->list()->size(), icon_names().size() + 1));
    };
}};
