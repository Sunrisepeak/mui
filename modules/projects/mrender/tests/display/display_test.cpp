import std;
import mrender.display;
import mlibs.geom;
import mlibs.memory;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace render = mrender;
namespace geom = mlibs::geom;

static UTest cases{"render.display", [] {

    "affine transforms"_test = [] {
        auto m = geom::Affine::translate(10, 5) * geom::Affine::scale(2, 3);
        auto p = m.apply({1, 1});
        expect(p == geom::Point{12, 8});
        auto inv = m.inverse();
        expect(inv.has_value());
        auto back = inv->apply(p);
        expect(near(back.x, 1, 1e-6));
        expect(near(back.y, 1, 1e-6));
        expect(!geom::Affine::scale(0, 1).inverse().has_value());
        auto r = render::rotate(mlibs::math::det::half_pi).apply({1, 0});
        expect(near(r.x, 0, 1e-6));
        expect(near(r.y, 1, 1e-6));
        expect(geom::Affine{}.identity());
    };

    "paths"_test = [] {
        render::Path p;
        p.add_rounded_rect({0, 0, 100, 40}, geom::CornerRadii::all(8));
        expect(p.bounds() == geom::Rect{0, 0, 100, 40});
        render::Path q;
        q.add_rounded_rect({0, 0, 10, 10}, geom::CornerRadii::all(50));  // radii clamp to the box
        expect(q.bounds() == geom::Rect{0, 0, 10, 10});
        render::Path arc;
        arc.move_to({0, 0}).arc_to({50, 50}, 0, false, true, {100, 0});
        auto end = arc.points().back();
        expect(near(end.x, 100, 1e-3));
        expect(near(end.y, 0, 1e-3));
        expect(arc.bounds().y < -45) << "a half circle bulges by its radius";
        auto moved = p.transformed(geom::Affine::translate(5, 5));
        expect(moved.bounds() == geom::Rect{5, 5, 100, 40});
    };

    "a range of a list recoloured: its solid paints and shadows, not the commands around it"_test = [] {
        render::DisplayList dl;
        dl.fill_rect({0, 0, 10, 10}, render::Paint::solid(geom::Color::hex(0xff0000)));
        dl.fill_rect({0, 0, 10, 10}, render::Paint::solid(geom::Color::hex(0x00ff00)));
        dl.box_shadow({0, 0, 10, 10}, {}, {2, 2}, 4, 0, geom::Color::hex(0x0000ff), false);
        dl.fill_rect({0, 0, 10, 10}, render::Paint::solid(geom::Color::hex(0xffff00)));
        const auto grey = [](geom::Color c) {
            const float y = 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
            return geom::Color{y, y, y, c.a};
        };
        dl.recolor(1, 3, grey);
        auto colour = [&](std::size_t i) {
            return std::visit([](const auto& c) -> geom::Color {
                if constexpr (requires { c.paint; }) return c.paint.color;
                else if constexpr (requires { c.color; }) return c.color;
                else return {};
            }, dl.commands()[i]);
        };
        expect(colour(0) == geom::Color::hex(0xff0000) && colour(3) == geom::Color::hex(0xffff00)) << "outside the range: as drawn";
        expect(colour(1).r == colour(1).g && colour(1).g == colour(1).b && colour(2).r == colour(2).b) << "inside: grey";
    };

    "lists hash by content and stay balanced"_test = [] {
        auto build = [](render::DisplayList& dl, float x) {
            dl.begin_node(1);
            dl.push_clip({0, 0, 100, 100}, geom::CornerRadii::all(4));
            dl.fill_round_rect({x, 0, 50, 20}, geom::CornerRadii::all(6), render::Paint::solid(geom::Color::hex(0x336699)));
            render::Path p;
            p.move_to({0, 0}).line_to({10, 10});
            dl.stroke_path(p, {.width = 2}, render::Paint::solid(geom::Color{}));
            std::array<render::Glyph, 2> glyphs{{{5, {0, 0}}, {6, {7, 0}}}};
            dl.draw_glyphs({1}, 14, {2, 12}, glyphs, render::Paint::solid(geom::Color{}));
            dl.pop_clip();
            dl.end_node();
        };
        render::DisplayList a, b, c;
        build(a, 1);
        build(b, 1);
        build(c, 2);
        expect(a.balanced());
        expect(eq(a.hash(), b.hash()));
        expect(a.hash() != c.hash());
        render::DisplayList d;
        d.append(a);
        expect(eq(d.hash(), a.hash()));
        a.clear();
        expect(a.empty());
        expect(eq(d.hash(), b.hash()), std::source_location::current());
        render::DisplayList bad;
        bad.pop_layer();
        expect(!bad.balanced());
    };

    "a track matte: its matte, its content, balanced, hashed by mode, copied whole"_test = [] {
        auto matte = [](render::DisplayList& dl, render::MatteMode mode) {
            dl.push_matte(mode);
            dl.fill_rect({0, 0, 20, 20}, geom::Color::white());
            dl.matte_content();
            dl.fill_rect({5, 5, 20, 20}, geom::Color::hex(0x336699));
            dl.pop_matte();
        };
        render::DisplayList alpha, luminance, nested;
        matte(alpha, render::MatteMode::alpha);
        matte(luminance, render::MatteMode::luminance_inverted);
        expect(alpha.balanced());
        expect(eq(alpha.size(), std::size_t{5}));
        expect(std::holds_alternative<render::PushMatte>(alpha.commands()[0]));
        expect(std::get<render::PushMatte>(luminance.commands()[0]).mode == render::MatteMode::luminance_inverted);
        expect(std::holds_alternative<render::MatteContent>(alpha.commands()[2]));
        expect(std::holds_alternative<render::PopMatte>(alpha.commands()[4]));
        expect(alpha.hash() != luminance.hash());
        render::DisplayList copy;
        copy.append(alpha);
        expect(eq(copy.hash(), alpha.hash()));
        // A matte inside a matte's content.
        nested.push_matte(render::MatteMode::alpha_inverted);
        nested.fill_rect({0, 0, 4, 4}, geom::Color::white());
        nested.matte_content();
        matte(nested, render::MatteMode::luminance);
        nested.pop_matte();
        expect(nested.balanced());

        render::DisplayList twice, open, stray;
        twice.push_matte();
        twice.matte_content();
        twice.matte_content();
        twice.pop_matte();
        expect(!twice.balanced());
        open.push_matte();
        open.matte_content();
        expect(!open.balanced());
        stray.matte_content();
        expect(!stray.balanced());
    };
}};
