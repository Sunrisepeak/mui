// Formulas set in Latin Modern Math through this shaper: the layout twice to the same bytes, and side by side with
// XeTeX and KaTeX on a corpus. XeTeX's numbers: XeTeX 3.141592653-2.6-0.999995 (TeX Live 2023), plain format,
// Computer Modern at 10 pt, each formula's \hbox{$\displaystyle …$} width, height and depth (Knuth's TeX 3.141592653
// gives the same digits). KaTeX's: 0.16.47, renderToHTMLTree in display mode, the height and depth of its line
// (KaTeX leaves widths to the browser). All in ems, measured 2026-12-20. Latin Modern is Computer Modern's design
// in OpenType, its MATH constants Computer Modern's font parameters.
import std;
import mlibs.text;
import mlibs.text.harfbuzz;
import mlibs.text.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace text = mlibs::text;
namespace math = mlibs::text::math;

namespace {

std::filesystem::path here() { return std::filesystem::path(std::source_location::current().file_name()).parent_path(); }

struct Measured {
    float width = 0, height = 0, depth = 0;
};
struct KatexMeasured {
    float height = 0, depth = 0;
};
struct Row {
    std::string_view latex;
    Measured         xetex;
    KatexMeasured    katex;
};

constexpr std::array<Row, 16> corpus{{
    {R"(x^2)", {1.02014f, 0.86400f, 0.00000f}, {0.86411f, 0.00000f}},
    {R"(x_i^2)", {1.02014f, 0.86400f, 0.24722f}, {0.86411f, 0.24700f}},
    {R"(\frac{a+b}{c})", {2.41997f, 1.37095f, 0.68595f}, {1.37144f, 0.68600f}},
    {R"(\frac{1}{\sqrt{x^2+1}})", {3.81569f, 1.32095f, 0.92999f}, {1.32144f, 0.93000f}},
    {R"(\sqrt[3]{x})", {1.46738f, 0.84909f, 0.19090f}, {0.84916f, 0.19084f}},
    {R"(\sum_{i=1}^{n} i^2)", {2.40424f, 1.65139f, 1.27987f}, {1.65140f, 1.27767f}},
    {R"(\int_0^1 f(x)\,dx)", {4.82049f, 1.56501f, 0.91112f}, {1.56401f, 0.91195f}},
    {R"(\left( \frac{a}{b} \right))", {1.96303f, 1.15001f, 0.68595f}, {1.15000f, 0.68600f}},
    {R"(\hat{a} + \bar{x})", {2.32233f, 0.69444f, 0.08333f}, {0.69444f, 0.08333f}},
    {R"(\begin{pmatrix} a & b \\ c & d \end{pmatrix})", {3.85463f, 1.45001f, 0.95001f}, {1.45000f, 0.95003f}},
    {R"(e^{i\pi} + 1 = 0)", {4.84684f, 0.87609f, 0.08333f}, {0.87466f, 0.08333f}},
    {R"(\lim_{n \to \infty} (1 + \frac{1}{n})^n)", {5.97334f, 1.32095f, 0.70000f}, {1.32144f, 0.70000f}},
    {R"(a^{b^{c}})", {1.30497f, 0.92995f, 0.00000f}, {0.92998f, 0.00000f}},
    {R"(\sqrt{\frac{a}{b}})", {1.76859f, 1.54438f, 0.89564f}, {1.54466f, 0.89534f}},
    {R"(x = \frac{-b \pm \sqrt{b^2-4ac}}{2a})", {8.96868f, 1.58984f, 0.68595f}, {1.59039f, 0.68600f}},
    {R"(\left[ \frac{\frac{a}{b}}{c} \right])", {1.96932f, 1.45001f, 0.95001f}, {1.45000f, 0.95003f}},
}};

template <typename Item>
std::vector<std::uint8_t> bytes_of(const std::vector<Item>& items) {
    std::vector<std::uint8_t> out(items.size() * sizeof(Item));
    if (!items.empty()) std::memcpy(out.data(), items.data(), out.size());
    return out;
}

}  // namespace

UTest cases{"text.harfbuzz.formula", [] {
    text::FontCollection fonts{text::harfbuzz::shaper()};
    const auto face = fonts.add_file(here().parent_path().parent_path() / "fonts" / "math" / "latinmodern-math.otf");
    expect(fatal(face.has_value())) << (face ? "" : face.error());
    const text::ShaperFace* shaper_face = fonts.shaper_face(*face);
    const std::uint32_t units = fonts.face(*face).units_per_em;

    "the corpus laid out twice: the same bytes; and its numbers beside XeTeX's and KaTeX's"_test = [&] {
        double width_sum = 0, height_sum = 0, depth_sum = 0, katex_sum = 0;
        float width_worst = 0, height_worst = 0, depth_worst = 0, katex_worst = 0;
        std::println("{:<44} {:>23} {:>23} {:>15}", "formula (em)", "ours w / h / d", "XeTeX w / h / d", "KaTeX h / d");
        for (const auto& row : corpus) {
            const auto formula = math::parse(row.latex);
            expect(fatal(formula.has_value())) << row.latex << (formula ? "" : ": " + formula.error().what);
            const auto first = math::layout(*formula, *shaper_face, units, {.size = 1});
            const auto second = math::layout(*math::parse(row.latex), *shaper_face, units, {.size = 1});
            expect(fatal(first.has_value() && second.has_value())) << row.latex << (first ? "" : ": " + first.error().what);
            expect(bytes_of(first->glyphs) == bytes_of(second->glyphs) && bytes_of(first->rules) == bytes_of(second->rules) &&
                   bytes_of(first->nodes) == bytes_of(second->nodes))
                << row.latex;
            std::println("{:<44} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f}", row.latex, first->width, first->ascent,
                         first->descent, row.xetex.width, row.xetex.height, row.xetex.depth, row.katex.height, row.katex.depth);
            const float width_off = std::abs(first->width - row.xetex.width);
            const float height_off = std::abs(first->ascent - row.xetex.height);
            const float depth_off = std::abs(first->descent - row.xetex.depth);
            width_sum += width_off;
            height_sum += height_off;
            depth_sum += depth_off;
            width_worst = std::max(width_worst, width_off);
            height_worst = std::max(height_worst, height_off);
            depth_worst = std::max(depth_worst, depth_off);
            const float katex_off = std::max(std::abs(first->ascent - row.katex.height), std::abs(first->descent - row.katex.depth));
            katex_sum += katex_off;
            katex_worst = std::max(katex_worst, katex_off);
        }
        const auto count = static_cast<double>(corpus.size());
        std::println("from XeTeX, mean / worst (em): width {:.4f} / {:.4f}, height {:.4f} / {:.4f}, depth {:.4f} / {:.4f}", width_sum / count, width_worst,
                     height_sum / count, height_worst, depth_sum / count, depth_worst);
        std::println("from KaTeX, mean / worst of height and depth (em): {:.4f} / {:.4f}", katex_sum / count, katex_worst);
        // The distances measured on 2026-12-20, as a ratchet: they may only shrink. What remains is each system's
        // own data, not the rules: OpenType's one SuperscriptShiftUp (0.363) where TeX raises 0.413 in display
        // style; Latin Modern's ink boxes (x's 0.011 overshoot) where TFM gives 0; Latin Modern's display ∑ 1.4 em
        // tall where Computer Modern's is 1.6, and TeX's big_op_spacing5 (0.1 em past limits) that OpenType has no
        // constant for; SubscriptBaselineDropMin 0.2 where TeX's sub_drop is 0.05; plain TeX's \pmatrix with a thin
        // space each side, amsmath's (KaTeX's, ours) without.
        expect(width_sum / count <= 0.0341 && width_worst <= 0.3097) << "width";
        expect(height_sum / count <= 0.0333 && height_worst <= 0.1858) << "height";
        expect(depth_sum / count <= 0.0273 && depth_worst <= 0.1912) << "depth";
        expect(katex_sum / count <= 0.0440 && katex_worst <= 0.1890) << "KaTeX";
    };
}};
