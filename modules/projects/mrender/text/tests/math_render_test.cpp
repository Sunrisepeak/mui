// A formula drawn: mlibs.text's layout of it in Latin Modern Math, painted by mrender.text.math into a display list
// and composed by the frame with object ids, so a pixel answers the term that drew it (frame.at → the node's id →
// the formula's node and its address).
import std;
import mlibs.geom;
import mlibs.text;
import mlibs.text.harfbuzz;
import mlibs.text.math;
import mlibs.image;
import mlibs.testing;
import mcpplibs.mtest;
import mrender.frame;
import mrender.text;
import mrender.text.math;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace text = mlibs::text;
namespace math = mlibs::text::math;
namespace geom = mlibs::geom;

namespace {


struct Drawn {
    math::Formula            formula;
    math::Layout             placed;
    mrender::raster::Surface surface{1, 1};
    mrender::CpuFrame        frame;
    geom::Point              origin;
};

// The formula laid out at 48 px an em and drawn on white, its baseline 16 px below its ascent.
std::unique_ptr<Drawn> draw(text::FontCollection& fonts, text::FaceId face, std::string_view latex) {
    auto drawn = std::make_unique<Drawn>();
    auto formula = math::parse(latex);
    expect(fatal(formula.has_value()));
    drawn->formula = std::move(*formula);
    auto placed = math::layout(drawn->formula, *fonts.shaper_face(face), fonts.face(face).units_per_em, {.size = 48});
    expect(fatal(placed.has_value())) << (placed ? "" : placed.error().what);
    drawn->placed = std::move(*placed);
    drawn->origin = {16, 16 + std::ceil(drawn->placed.ascent)};
    mrender::DisplayList list;
    mrender::text::math::paint(drawn->placed, fonts.font(face, 400), list, drawn->origin, mrender::Paint::solid(geom::Color::hex(0x0f172a)));
    static mrender::text::GlyphCache glyphs(fonts);
    drawn->surface = mrender::raster::Surface(static_cast<int>(std::ceil(drawn->placed.width)) + 32,
                                              static_cast<int>(std::ceil(drawn->placed.ascent + drawn->placed.descent)) + 32);
    const std::array layers{mrender::FrameLayer{.name = "formula", .list = &list, .resources = {nullptr, &glyphs}, .object_ids = true}};
    const auto& report = drawn->frame.render(layers, drawn->surface, {.background = geom::Color::white()});
    expect(eq(report.layers[0].report.missing_glyphs, std::size_t{0}));
    return drawn;
}

// The pixels of a node's box (laid out, then moved to the origin) whose drawer the frame names.
std::map<std::string, int> terms_in(const Drawn& drawn, std::string_view address) {
    const math::Node* node = drawn.formula.find(address);
    expect(fatal(node != nullptr)) << address;
    const auto& box = drawn.placed.nodes[static_cast<std::size_t>(node - drawn.formula.nodes.data())];
    std::map<std::string, int> out;
    for (int y = static_cast<int>(drawn.origin.y + box.y - box.ascent); y < static_cast<int>(drawn.origin.y + box.y + box.descent); ++y)
        for (int x = static_cast<int>(drawn.origin.x + box.x); x < static_cast<int>(drawn.origin.x + box.x + box.width); ++x) {
            const auto source = drawn.frame.at(x, y);
            if (source.layer < 0) continue;
            const math::Node* term = drawn.formula.by_id(source.object);
            ++out[term ? term->address : std::string("(not the formula's)")];
        }
    return out;
}

}  // namespace

UTest cases{"mrender.text.math", [] {
    static text::FontCollection fonts{text::harfbuzz::shaper()};
    // Latin Modern Math as a program has it: installed beside the test by mlibs.text.fonts.math (this repository alone too).
    static const auto file = text::FontCollection::default_file("latinmodern-math.otf");
    expect(fatal(file.has_value())) << "latinmodern-math.otf in the program's fonts/ (the dev-dependency mlibs.text.fonts.math)";
    static const auto face = fonts.add_file(*file);
    expect(fatal(face.has_value())) << (face ? "" : face.error());

    "a pixel answers the term that drew it: a letter, an exponent, the fraction bar, the radical sign"_test = [] {
        const auto drawn = draw(fonts, *face, R"(\frac{a+b}{\sqrt{x^2+1}})");
        const auto dir = scratch_dir("text-math");
        mlibs::image::View view{reinterpret_cast<const std::uint8_t*>(drawn->surface.pixels().data()), drawn->surface.width(), drawn->surface.height(),
                                drawn->surface.width() * 4};
        expect(mlibs::image::save_png(dir / "fraction.png", view).has_value());
        std::println("    {:016x} ({})", drawn->surface.hash(), (dir / "fraction.png").generic_string());
        // Every pixel drawn is the formula's, and the terms are where their boxes are.
        for (const auto* address : {"0.num.0", "0.num.1", "0.num.2", "0.den.body.0.base", "0.den.body.0.sup", "0.den.body.2"}) {
            const auto found = terms_in(*drawn, address);
            expect(found.contains(address) && found.at(address) > 10) << address << ": " << found.size() << " terms there";
            expect(!found.contains("(not the formula's)"));
        }
        // The bar: the fraction's own pixels, in the middle of its rule.
        const auto& bar = *std::ranges::find(drawn->placed.rules, drawn->formula.find("0")->id, &math::RuleItem::node);
        const auto at_bar = drawn->frame.at(static_cast<int>(drawn->origin.x + bar.x + bar.width / 2), static_cast<int>(drawn->origin.y + bar.y + bar.height / 2));
        expect(at_bar.layer == 0 && drawn->formula.by_id(at_bar.object) == drawn->formula.find("0")) << "the fraction";
        // The radical's sign and its rule: the radical's.
        const auto radical = terms_in(*drawn, "0.den");
        expect(radical.contains("0.den") && radical.at("0.den") > 20) << "the radical's sign and rule";
        // Off the formula: nothing.
        expect(eq(drawn->frame.at(1, 1).layer, -1));
    };

    "an item's colour over the formula's paint, a background under its glyphs, a cancel's diagonal"_test = [] {
        const auto drawn = draw(fonts, *face, R"(\textcolor{red}{x} \colorbox{#00c000}{y} \cancel{z})");
        // The pixels of a node's box that meet `test`.
        const auto count = [&](std::string_view address, auto test) {
            const auto& box = drawn->placed.nodes[static_cast<std::size_t>(drawn->formula.find(address) - drawn->formula.nodes.data())];
            int found = 0;
            for (int y = static_cast<int>(drawn->origin.y + box.y - box.ascent); y < static_cast<int>(drawn->origin.y + box.y + box.descent); ++y)
                for (int x = static_cast<int>(drawn->origin.x + box.x); x < static_cast<int>(drawn->origin.x + box.x + box.width); ++x)
                    found += test(drawn->surface.pixels()[static_cast<std::size_t>(y * drawn->surface.width() + x)]) ? 1 : 0;
            return found;
        };
        const auto red = [](mrender::raster::Rgba8 pixel) { return pixel.r > 200 && pixel.g < 80 && pixel.b < 80; };
        const auto green = [](mrender::raster::Rgba8 pixel) { return pixel.g > 150 && pixel.r < 60 && pixel.b < 60; };
        const auto ink = [](mrender::raster::Rgba8 pixel) { return pixel.r < 60 && pixel.g < 60 && pixel.b < 80; };
        expect(fatal(drawn->formula.find("0") != nullptr && drawn->formula.find("1") != nullptr && drawn->formula.find("2") != nullptr));
        expect(count("0", red) > 20) << "x in red";
        expect(count("1", green) > 200 && count("1", ink) > 20) << "y's background green, y drawn over it";
        // The diagonal: ink past the letter, in the box's corners.
        const auto& cancelled = drawn->placed.nodes[static_cast<std::size_t>(drawn->formula.find("2") - drawn->formula.nodes.data())];
        const auto corner = drawn->surface.pixels()[static_cast<std::size_t>(
            static_cast<int>(drawn->origin.y + cancelled.y + cancelled.descent - 2) * drawn->surface.width() + static_cast<int>(drawn->origin.x + cancelled.x + 2))];
        expect(ink(corner) || corner.r < 160) << "the line at the bottom left corner";
    };

    "the same formula, the same pixels; x^2 → x^3 changes only the exponent's"_test = [] {
        const auto square = draw(fonts, *face, "x^2"), again = draw(fonts, *face, "x^2"), cube = draw(fonts, *face, "x^3");
        expect(eq(square->surface.hash(), again->surface.hash()));
        expect(eq(square->surface.width(), cube->surface.width()) && eq(square->surface.height(), cube->surface.height()));
        if (square->surface.width() != cube->surface.width() || square->surface.height() != cube->surface.height()) return;
        const auto exponent = square->formula.find("0.sup")->id;
        // The exponent's box in either picture, a pixel wider for the antialiased edge.
        const auto box_of = [](const Drawn& drawn) {
            const auto& box = drawn.placed.nodes[static_cast<std::size_t>(drawn.formula.find("0.sup") - drawn.formula.nodes.data())];
            return std::array{drawn.origin.x + box.x - 1, drawn.origin.y + box.y - box.ascent - 1, drawn.origin.x + box.x + box.width + 1,
                              drawn.origin.y + box.y + box.descent + 1};
        };
        const auto first = box_of(*square), second = box_of(*cube);
        const auto inside = [](const std::array<float, 4>& box, int x, int y) {
            return x + 1 > box[0] && x < box[2] && y + 1 > box[1] && y < box[3];
        };
        int changed = 0, outside = 0;
        for (int y = 0; y < square->surface.height(); ++y)
            for (int x = 0; x < square->surface.width(); ++x) {
                const auto index = static_cast<std::size_t>(y * square->surface.width() + x);
                if (std::memcmp(&square->surface.pixels()[index], &cube->surface.pixels()[index], sizeof(square->surface.pixels()[index])) == 0) continue;
                ++changed;
                // Changed: inside the exponent's box, and drawn by the exponent or by nothing (an edge's coverage).
                const auto before = square->frame.at(x, y).object, after = cube->frame.at(x, y).object;
                const bool others = (before != 0 && before != exponent) || (after != 0 && after != exponent);
                if (others || !(inside(first, x, y) || inside(second, x, y))) ++outside;
            }
        expect(changed > 20 && eq(outside, 0)) << changed << " pixels changed, " << outside << " of them not the exponent's";
    };
}};
