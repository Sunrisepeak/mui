// A face's MATH table through mlibs.text's slot (ShaperFace::math), as the HarfBuzz shaper reads it: Latin Modern
// Math's constants, italic corrections, accent attachments, variants and assemblies, and MathTestFontFull's math
// kerns, each against what fontTools reads from the same files (an independent reader); a face without the table
// answers none.
import std;
import mlibs.text;
import mlibs.text.harfbuzz;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace text = mlibs::text;

namespace {

std::filesystem::path here() { return std::filesystem::path(std::source_location::current().file_name()).parent_path(); }

struct Opened {
    text::FontCollection fonts{text::harfbuzz::shaper()};
    const text::ShaperFace* face = nullptr;
    explicit Opened(const std::filesystem::path& file) {
        const auto id = fonts.add_file(file);
        expect(fatal(id.has_value())) << (id ? "" : id.error());
        face = fonts.shaper_face(*id);
    }
};

std::filesystem::path latin_modern() {
    if (const auto found = text::FontCollection::default_file("latinmodern-math.otf")) return *found;
    return here().parent_path().parent_path() / "fonts" / "math" / "latinmodern-math.otf";
}

}  // namespace

UTest cases{"text.harfbuzz.math", [] {
    "Latin Modern Math's constants, as fontTools reads them"_test = [] {
        Opened font{here().parent_path().parent_path() / "fonts" / "math" / "latinmodern-math.otf"};
        const auto* math = font.face->math();
        expect(fatal(math != nullptr));
        constexpr std::array<std::int32_t, text::math_constant_count> expected{
            70, 50, 1300, 1300, 154, 250, 450, 664, 247, 344, 200, 363, 289, 108, 250, 160, 344, 56, 200, 111, 167, 600, 444, 677, 345, 686, 120, 280,
            111, 600, 200, 167, 394, 677, 345, 686, 40, 120, 40, 40, 120, 350, 96, 120, 40, 40, 120, 40, 40, 50, 148, 40, 40, 278, -556, 60};
        for (std::size_t index = 0; index < expected.size(); ++index)
            expect(eq(math->constant(static_cast<text::MathConstant>(index)), expected[index])) << "constant " << index;
        expect(eq(math->min_connector_overlap(), 20));
    };

    "Latin Modern Math's glyphs: italic corrections, accent attachments, variants and assemblies"_test = [] {
        Opened font{latin_modern()};
        const auto* math = font.face->math();
        expect(fatal(math != nullptr));
        const auto f = font.face->glyph(U'f'), italic_f = font.face->glyph(U'\U0001D453'), italic_a = font.face->glyph(U'\U0001D44E');
        expect(eq(f, 71u) && eq(italic_f, 1301u) && eq(italic_a, 1296u));
        expect(eq(math->italic_correction(f), 79) && eq(math->italic_correction(italic_f), 90) && eq(math->italic_correction(italic_a), 0));
        expect(math->top_accent_attachment(italic_f) == std::optional<std::int32_t>(464) && math->top_accent_attachment(italic_a) == std::optional<std::int32_t>(287));
        expect(math->top_accent_attachment(font.face->glyph(U'A')) == std::optional<std::int32_t>(375) && !math->top_accent_attachment(font.face->glyph(U' ')).has_value());
        // A parenthesis: eight sizes, then three parts (the middle repeats).
        const auto paren = math->variants(font.face->glyph(U'('), true);
        expect(fatal(eq(paren.size(), std::size_t{8})));
        expect(eq(paren[0].glyph, 9u) && eq(paren[0].advance, 997) && eq(paren[7].glyph, 2499u) && eq(paren[7].advance, 2991));
        const auto built = math->assembly(font.face->glyph(U'('), true);
        expect(fatal(built.has_value() && eq(built->parts.size(), std::size_t{3})));
        expect(eq(built->parts[0].glyph, 2503u) && eq(built->parts[0].end_connector, 249) && eq(built->parts[0].full_advance, 1495) && !built->parts[0].extender);
        expect(eq(built->parts[1].glyph, 2504u) && eq(built->parts[1].start_connector, 498) && built->parts[1].extender);
        // A brace: five parts, two extenders; a summation: two sizes and no assembly.
        const auto brace = math->assembly(font.face->glyph(U'{'), true);
        expect(brace && eq(brace->parts.size(), std::size_t{5}) && brace->parts[1].extender && brace->parts[3].extender && !brace->parts[2].extender);
        const auto sum = math->variants(font.face->glyph(U'∑'), true);
        expect(eq(sum.size(), std::size_t{2}) && eq(sum[1].glyph, 3074u) && eq(sum[1].advance, 1401));
        expect(!math->assembly(font.face->glyph(U'∑'), true).has_value() && math->variants(font.face->glyph(U'('), false).empty());
        const auto radical = math->assembly(font.face->glyph(U'√'), true);
        expect(radical && eq(radical->parts.size(), std::size_t{3}) && eq(radical->parts[2].full_advance, 620));
        // A glyph's box in design units: an x stands on the baseline.
        const auto x = font.face->box(font.face->glyph(U'x'));
        expect(x.advance > 0 && x.top > 0 && x.bottom <= 0 && x.right > x.left);
    };

    "math kerns: the step above the height, the last above every step (MathTestFontFull's)"_test = [] {
        Opened font{here() / "fonts" / "MathTestFontFull.otf"};
        const auto* math = font.face->math();
        expect(fatal(math != nullptr));
        const auto i = font.face->glyph(U'I');
        expect(eq(i, 10u));
        // Top right of I: heights 14, 23, …, 86; kerns 31, 52, …, 220.
        for (const auto& [height, kern] : std::array<std::pair<std::int32_t, std::int32_t>, 7>{{{7, 31}, {14, 52}, {20, 52}, {23, 73}, {32, 94}, {86, 220}, {96, 220}}})
            expect(eq(math->kern(i, text::MathCorner::top_right, height), kern)) << "at " << height;
        expect(eq(math->kern(i, text::MathCorner::top_left, 39), 55) && eq(math->kern(i, text::MathCorner::bottom_right, 39), 22) &&
               eq(math->kern(i, text::MathCorner::bottom_left, 39), 50));
        expect(eq(math->kern(font.face->glyph(U'V'), text::MathCorner::bottom_right, 10), 0)) << "no kern at that corner";
    };

    "a face without a MATH table has none"_test = [] {
        Opened font{here().parent_path().parent_path() / "fonts" / "Inter.ttf"};
        expect(font.face->math() == nullptr);
        expect(font.face->glyph(U'A') != 0u);
    };
}};
