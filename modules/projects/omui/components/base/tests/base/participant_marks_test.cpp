// Participants' marks (D-419): everyone else's pointers, selections, focuses and holdings from the books, where a
// drawer places them; how each looks is the theme's, by participant, then role, then part; drawn, a pointer's hot
// spot is at the place pointed at, a rested one a dot, a hidden one nothing.
import std;
import mlibs.text.harfbuzz;
import meng.agent;
import mrender.vector;
import omui.ui.base;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace mlibs::testing;
using namespace omui;
namespace kernel = meng::agent;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

// Where the drawer shows the document's things: two rows; a place within one is from its top left.
std::optional<Rect> shown_at(const kernel::Target& target, const kernel::Place* within) {
    if (target.subject != "doc" || (target.at != "a" && target.at != "b")) return std::nullopt;
    const Rect row{40, target.at == "a" ? 40.0f : 120.0f, 120, 30};
    if (within && within->count >= 2) return Rect{row.x + static_cast<float>(within->at[0]), row.y + static_cast<float>(within->at[1]), 0, 0};
    return row;
}

// The marks painted over a white page, at this theme.
struct Drawn {
    Headless h;
    Drawn(std::vector<ParticipantMark> marks, Theme theme = Theme::light())
        : h(HeadlessOptions{.size = {240, 200}, .theme = std::move(theme), .fonts = &fonts()}) {
        auto label = std::make_shared<parts::Label>();
        h.mount("main", painter({.width = 240, .height = 200, .paint = [marks, label](PaintContext& ctx) {
                                     ctx.list.fill_rect({0, 0, 240, 200}, mrender::Paint::solid(Color::white()));
                                     for (const ParticipantMark& mark : marks) paint_mark(ctx, mark, *label);
                                 }}));
        h.step();
    }
    mrender::raster::Rgba8 at(int x, int y) { return h.pixels().at(x, y); }
};

bool near(mrender::raster::Rgba8 pixel, int r, int g, int b) { return std::abs(pixel.r - r) <= 24 && std::abs(pixel.g - g) <= 24 && std::abs(pixel.b - b) <= 24; }

ParticipantMark pointer_at(float x, float y, double rested = 0) {
    return {.kind = MarkKind::pointer, .participant = "agent:ada", .role = {}, .hue = 1, .box = {x, y, 0, 0}, .address = {}, .property = {}, .subtree = false, .doing = {}, .rested = rested};
}

}  // namespace

static UTest cases{"ui.base.participant_marks", [] {
    register_base_components();

    "everyone else's from the books, placed by the drawer; one's own and what is not shown are left out"_test = [] {
        kernel::Presence book;
        book.point("person:alice", kernel::Pointed{.target = {"doc", "a"}, .place = {{5, 6}, 2}, .time = {}, .doing = "drag"}, 10);
        book.select("agent:ada", {{"doc", "b"}, {"doc", "elsewhere"}}, 11);
        book.point("agent:ada", kernel::Pointed{.target = {"doc", "b"}, .place = {}, .time = {}, .doing = {}}, 11);
        book.focus("agent:bo", kernel::Target{"doc", "a"}, 12);
        kernel::Claims claims;
        expect(claims.claim({.part = "doc/a", .intent = "tuning", .seconds = 30}, "agent:bo;via=service:s1", 12).has_value());
        const std::vector<ParticipantMark> marks = participant_marks(book, claims.held(14), "agent:ada;via=service:s2", 14, shown_at);
        expect(fatal(eq(marks.size(), std::size_t{3}))) << marks.size();
        // Frames first, the pointer over them.
        expect(marks[0].kind == MarkKind::focus && marks[0].participant == "agent:bo" && marks[0].hue == 1) << "colours among the others";
        expect(marks[1].kind == MarkKind::claim && marks[1].participant == "agent:bo" && marks[1].doing == "tuning");
        expect(marks[2].kind == MarkKind::pointer && marks[2].participant == "person:alice" && marks[2].hue == 0 && marks[2].rested == 4);
        expect(marks[2].box == Rect{45, 46, 0, 0}) << "its place within the row";
        expect(eq(mark_said(marks[2]), std::string("alice points here · drag")));
    };

    "the theme's look of a mark: the participant's own, else their role's, else the part's"_test = [] {
        Theme theme = Theme::light();
        expect(theme.mark("pointer").stay == 3.0f && !theme.mark("pointer").figure.path.empty());
        expect(theme.mark("pointer.hand").figure.hot == Point{7, 1.5f});
        theme.marks["pointer@reviewer"] = theme.mark("pointer.hand");
        theme.marks["pointer:agent:ada"] = {.hidden = true};
        expect(theme.mark("pointer", "agent:ada", "reviewer").hidden);
        expect(theme.mark("pointer", "agent:bo", "reviewer").figure == theme.mark("pointer.hand").figure);
        expect(theme.mark("pointer", "agent:bo", "author") == theme.mark("pointer"));
    };

    "the default figures, light and dark, at 1x and 2x (kept as media/participant-marks.webp)"_test = [] {
        const std::filesystem::path kept = scratch_dir("ui-participant-marks");  // (emptied once)
        for (const float scale : {1.0f, 2.0f})
            for (const bool dark : {false, true}) {
                const Theme theme = dark ? Theme::dark_theme() : Theme::light();
                Theme with_figure = theme;
                with_figure.marks["pointer:agent:lin"] = theme.mark("pointer.hand");
                Headless h(HeadlessOptions{.size = {200, 56}, .scale = scale, .theme = with_figure, .fonts = &fonts()});
                auto label = std::make_shared<parts::Label>();
                const Color ground = theme.color("surface");
                h.mount("main", painter({.width = 200, .height = 56, .paint = [ground, label](PaintContext& ctx) {
                                             ctx.list.fill_rect({0, 0, 200, 56}, mrender::Paint::solid(ground));
                                             ParticipantMark arrow = pointer_at(16, 12);
                                             ParticipantMark lin = pointer_at(112, 12);
                                             lin.participant = "agent:lin";
                                             paint_mark(ctx, arrow, *label);
                                             paint_mark(ctx, lin, *label);
                                         }}));
                h.step();
                expect(h.save_png(kept / std::format("{}-{}x.png", dark ? "dark" : "light", static_cast<int>(scale))).has_value());
            }
    };

    "names stay within what is painted on: at its right and lower edges they go to the other side"_test = [] {
        // The page is 240 x 200, hue 1 is 0x7c3aed. A pill's right and lower padding holds no letters.
        const mlibs::geom::Point hot = Theme::light().mark("pointer", "agent:ada").figure.hot;
        {
            Drawn drawn({pointer_at(232, 192)});
            expect(near(drawn.at(static_cast<int>(232 - hot.x) - 3, static_cast<int>(192 - hot.y) - 9), 0x7c, 0x3a, 0xed)) << "above and left of the figure";
        }
        {
            ParticipantMark held = pointer_at(196, 184);
            held.kind = MarkKind::selection;
            held.box = {216, 184, 20, 12};
            Drawn drawn({held});
            // The frame is 2 outside the box; its name above it, ending where the frame ends.
            expect(near(drawn.at(236 - 1, 182 - 9), 0x7c, 0x3a, 0xed)) << "the name ends with the frame";
        }
    };

    "drawn: the hot spot at the place, a rested pointer a dot, a hidden one nothing"_test = [] {
        // hue 1 is 0x7c3aed.
        {
            Drawn drawn({pointer_at(100, 60)});
            expect(near(drawn.at(102, 66), 0x7c, 0x3a, 0xed)) << "the arrow's body below and right of its tip";
            expect(near(drawn.at(96, 56), 255, 255, 255)) << "nothing above the tip";
        }
        {
            Drawn drawn({pointer_at(100, 60, 5)});
            expect(near(drawn.at(100, 60), 0x7c, 0x3a, 0xed)) << "a dot on the place";
            expect(near(drawn.at(102, 72), 255, 255, 255)) << "no arrow";
        }
        {
            Theme theme = Theme::light();
            theme.marks["pointer:agent:ada"] = {.hidden = true};
            Drawn drawn({pointer_at(100, 60)}, theme);
            expect(near(drawn.at(102, 66), 255, 255, 255)) << "turned off for one participant";
        }
    };
}};
