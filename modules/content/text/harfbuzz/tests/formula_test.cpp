// Formulas set in Latin Modern Math and in STIX Two Math through this shaper, side by side with XeTeX, KaTeX and
// MathJax on a corpus of 278 (tests/data/formulas: corpus.txt, one formula a line; xetex.txt, xetex-stix.txt, katex.txt
// and mathjax.txt, their measures; README.md says how they were made). XeTeX's: XeLaTeX (XeTeX 3.141592653-2.6-0.999995, TeX Live 2023) with amsmath and unicode-math in
// the same face, each formula's \hbox{$\displaystyle …$} width, height and depth — the same font and its MATH table,
// so what differs is the layout. KaTeX's: 0.19.1, __renderToHTMLTree in display mode, its line's height and depth
// (its own fonts, Computer Modern's metrics; KaTeX leaves widths to the browser). MathJax's: 3.2.2's SVG output in
// display mode, its width, height and depth (its TeX fonts). All in ems. And every formula laid
// out twice to the same bytes.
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

std::vector<std::string> lines_of(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::vector<std::string> out;
    for (std::string line; std::getline(in, line);)
        if (!line.empty()) out.push_back(line);
    return out;
}

// "n 10.203pt 8.27838pt 0.11pt" (XeTeX's points of a 10 pt em) or "n 0.86411 0.00000" (KaTeX's ems): the numbers
// after the formula's, in ems; none for a line KaTeX refused.
std::vector<float> numbers(std::string_view line, float per_em) {
    std::vector<float> out;
    std::size_t at = line.find(' ');
    while (at != std::string_view::npos && at < line.size()) {
        const std::size_t begin = at + 1, end = std::min(line.find(' ', begin), line.size());
        std::string_view word = line.substr(begin, end - begin);
        if (word.ends_with("pt")) word.remove_suffix(2);
        float value = 0;
        if (std::from_chars(word.data(), word.data() + word.size(), value).ec != std::errc{}) return {};
        out.push_back(value / per_em);
        at = end;
    }
    return out;
}

template <typename Item>
std::vector<std::uint8_t> bytes_of(const std::vector<Item>& items) {
    std::vector<std::uint8_t> out(items.size() * sizeof(Item));
    if (!items.empty()) std::memcpy(out.data(), items.data(), out.size());
    return out;
}

struct Distance {
    double sum = 0;
    float  worst = 0;
    std::string where;
    void add(float off, std::string_view latex) {
        sum += off;
        if (off > worst) worst = off, where = latex;
    }
};

// A formula through MathML Core and back (the completion plan's ML20): "" when the formula read back from its MathML
// writes the same bytes and lays out to the same glyphs, rules and boxes; else what differs.
std::string through_mathml(const math::Formula& formula, const text::ShaperFace& face, std::uint32_t units) {
    const std::string written = math::to_mathml(formula);
    const auto again = math::from_mathml(written);
    if (!again) return "refused: " + again.error().what;
    if (math::to_mathml(*again) != written) return "written otherwise the second time";
    const auto first = math::layout(formula, face, units, {.size = 1}), second = math::layout(*again, face, units, {.size = 1});
    if (!first || !second) return "not laid out";
    if (bytes_of(first->glyphs) != bytes_of(second->glyphs) || bytes_of(first->rules) != bytes_of(second->rules) ||
        bytes_of(first->nodes) != bytes_of(second->nodes))
        return "laid out otherwise";
    return {};
}

// The corpus laid out in one face beside XeTeX's measures in that face (and KaTeX's, its own fonts): the distances, the
// farthest formulas printed side by side.
struct Beside {
    Distance width, height, depth, katex, mathjax;
    std::size_t count = 0, katex_count = 0, mathjax_count = 0;
    struct Row {
        float off;
        std::size_t at;
        float ours[3], theirs[3];
    };
    std::vector<Row> rows;  // the farthest first
    [[nodiscard]] double mean(const Distance& distance) const {
        return distance.sum / static_cast<double>(&distance == &katex ? katex_count : &distance == &mathjax ? mathjax_count : count);
    }
};

Beside beside_xetex(std::string_view name, const std::filesystem::path& font, std::string_view measures, const std::vector<std::string>& corpus,
                    const std::vector<std::string>& katex, const std::vector<std::string>& mathjax) {
    Beside out;
    text::FontCollection fonts{text::harfbuzz::shaper()};
    const auto face = fonts.add_file(font);
    expect(fatal(face.has_value())) << (face ? "" : face.error());
    const text::ShaperFace* shaper_face = fonts.shaper_face(*face);
    const std::uint32_t units = fonts.face(*face).units_per_em;
    const auto xetex = lines_of(here() / "data" / "formulas" / measures);
    expect(fatal(xetex.size() == corpus.size())) << measures << ": a line a formula";
    for (std::size_t at = 0; at < corpus.size(); ++at) {
        const std::string& latex = corpus[at];
        const auto formula = math::parse(latex);
        expect(fatal(formula.has_value())) << latex << (formula ? "" : ": " + formula.error().what);
        const auto first = math::layout(*formula, *shaper_face, units, {.size = 1});
        const auto second = math::layout(*math::parse(latex), *shaper_face, units, {.size = 1});
        expect(fatal(first.has_value() && second.has_value())) << latex << (first ? "" : ": " + first.error().what);
        expect(bytes_of(first->glyphs) == bytes_of(second->glyphs) && bytes_of(first->rules) == bytes_of(second->rules) &&
               bytes_of(first->nodes) == bytes_of(second->nodes))
            << latex;
        const auto tex = numbers(xetex[at], 10);
        expect(fatal(tex.size() == 3)) << measures << " line " << at + 1;
        const float width_off = std::abs(first->width - tex[0]), height_off = std::abs(first->ascent - tex[1]),
                    depth_off = std::abs(first->descent - tex[2]);
        out.width.add(width_off, latex), out.height.add(height_off, latex), out.depth.add(depth_off, latex);
        out.rows.push_back({std::max({width_off, height_off, depth_off}), at, {first->width, first->ascent, first->descent}, {tex[0], tex[1], tex[2]}});
        if (const auto js = numbers(katex[at], 1); js.size() == 2) {
            out.katex.add(std::max(std::abs(first->ascent - js[0]), std::abs(first->descent - js[1])), latex);
            ++out.katex_count;
        }
        if (const auto mj = numbers(mathjax[at], 1); mj.size() == 3) {
            out.mathjax.add(std::max({std::abs(first->width - mj[0]), std::abs(first->ascent - mj[1]), std::abs(first->descent - mj[2])}), latex);
            ++out.mathjax_count;
        }
    }
    out.count = corpus.size();
    std::ranges::sort(out.rows, std::greater{}, &Beside::Row::off);
    std::println("{:<64} {:>23} {:>23}", std::format("{}: the farthest from XeTeX first (em)", name), "ours w / h / d", "XeTeX w / h / d");
    for (std::size_t at = 0; at < out.rows.size() && (at < 12 || out.rows[at].off > 0.05f); ++at) {
        const auto& row = out.rows[at];
        std::println("{:<64} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f} {:>7.4f}", corpus[row.at].substr(0, 64), row.ours[0], row.ours[1], row.ours[2],
                     row.theirs[0], row.theirs[1], row.theirs[2]);
    }
    std::println("{}: {} formulas; from XeTeX, mean / worst (em): width {:.4f} / {:.4f}, height {:.4f} / {:.4f}, depth {:.4f} / {:.4f}", name,
                 out.count, out.mean(out.width), out.width.worst, out.mean(out.height), out.height.worst, out.mean(out.depth), out.depth.worst);
    std::println("{}: from KaTeX ({} formulas), mean / worst of height and depth (em): {:.4f} / {:.4f}", name, out.katex_count, out.mean(out.katex),
                 out.katex.worst);
    std::println("{}: from MathJax ({} formulas), mean / worst of width, height and depth (em): {:.4f} / {:.4f}", name, out.mathjax_count,
                 out.mean(out.mathjax), out.mathjax.worst);
    std::println("{}: worst: width `{}`, height `{}`, depth `{}`, KaTeX `{}`, MathJax `{}`", name, out.width.where, out.height.where, out.depth.where,
                 out.katex.where, out.mathjax.where);
    return out;
}

}  // namespace

UTest cases{"text.harfbuzz.formula", [] {
    const auto data = here() / "data" / "formulas";
    const auto fonts = here().parent_path().parent_path() / "fonts";
    const auto corpus = lines_of(data / "corpus.txt"), katex = lines_of(data / "katex.txt"), mathjax = lines_of(data / "mathjax.txt");

    "the corpus laid out twice to the same bytes; its widths, heights and depths beside XeTeX's and KaTeX's"_test = [&] {
        if (corpus.empty()) skip("tests/data is not reachable here (no host file system: the Web)");
        expect(fatal(corpus.size() >= 200 && katex.size() == corpus.size() && mathjax.size() == corpus.size())) << "the corpus and its measures";
        const auto beside = beside_xetex("Latin Modern Math", fonts / "math" / "latinmodern-math.otf", "xetex.txt", corpus, katex, mathjax);
        // The bar (the completion plan's ML3): from XeTeX, a mean of 0.02 em at most and a worst of 0.05 em, in each of
        // width, height and depth. One formula is set apart, by name: XeTeX gives a horizontal glyph assembly the
        // height of its last part, so the box of \overleftarrow (whose arrowhead is the first part) stops 0.08 em under
        // its ink, where \overrightarrow's and \overleftrightarrow's do not; ours is the ink's.
        constexpr std::string_view xetex_assembly_box = R"(\overleftarrow{AB})";
        expect(beside.mean(beside.width) <= 0.02 && beside.mean(beside.height) <= 0.02 && beside.mean(beside.depth) <= 0.02) << "the means";
        for (const auto& row : beside.rows) {
            if (row.off <= 0.05f) break;
            expect(corpus[row.at] == xetex_assembly_box && row.off <= 0.0801f) << corpus[row.at] << ": " << row.off << " em from XeTeX";
        }
        // Ratchets on what was measured (2026-12-21): the distances may only shrink.
        expect(beside.mean(beside.width) <= 0.0004 && beside.width.worst <= 0.0196) << "width";
        expect(beside.mean(beside.height) <= 0.0005 && beside.mean(beside.depth) <= 0.0004 && beside.depth.worst <= 0.0361) << "height and depth";
        expect(beside.mean(beside.katex) <= 0.0444) << "KaTeX's, its own fonts' metrics";
        expect(beside.mean(beside.mathjax) <= 0.1540) << "MathJax's, its own fonts' metrics and spacing";
    };

    // The second face (the completion plan's ML20): STIX Two Math, a Times-like face whose MATH table differs from
    // Latin Modern's where Latin Modern's numbers happen to equal TeX's (the stack shifts, the bar gaps), and which
    // has cut-in kerns (MathKernInfo); XeTeX measured in the same face (xetex-stix.txt), the same bar.
    "the same corpus in STIX Two Math beside XeTeX in that face"_test = [&] {
        if (corpus.empty()) skip("tests/data is not reachable here (no host file system: the Web)");
        const auto beside = beside_xetex("STIX Two Math", fonts / "stix" / "STIXTwoMath-Regular.ttf", "xetex-stix.txt", corpus, katex, mathjax);
        expect(beside.mean(beside.width) <= 0.02 && beside.mean(beside.height) <= 0.02 && beside.mean(beside.depth) <= 0.02) << "the means";
        for (const auto& row : beside.rows) {
            if (row.off <= 0.05f) break;
            expect(false) << corpus[row.at] << ": " << row.off << " em from XeTeX";
        }
        // Ratchets on what was measured (2026-12-21): the distances may only shrink.
        expect(beside.mean(beside.width) <= 0.0005 && beside.width.worst <= 0.0372) << "width";
        expect(beside.mean(beside.height) <= 0.0008 && beside.height.worst <= 0.0435) << "height";
        expect(beside.mean(beside.depth) <= 0.0006 && beside.depth.worst <= 0.0450) << "depth";
    };
    "every formula of the corpus through MathML Core and back: the same bytes written, the same layout in both faces"_test = [&] {
        if (corpus.empty()) skip("tests/data is not reachable here (no host file system: the Web)");
        text::FontCollection collection{text::harfbuzz::shaper()};
        const auto modern = collection.add_file(fonts / "math" / "latinmodern-math.otf"), stix = collection.add_file(fonts / "stix" / "STIXTwoMath-Regular.ttf");
        expect(fatal(modern.has_value() && stix.has_value()));
        std::size_t same = 0;
        std::uint64_t bytes = 0;
        for (const std::string& latex : corpus) {
            const auto formula = math::parse(latex);
            expect(fatal(formula.has_value())) << latex;
            bytes += math::to_mathml(*formula).size();
            const std::string in_modern = through_mathml(*formula, *collection.shaper_face(*modern), collection.face(*modern).units_per_em);
            const std::string in_stix = through_mathml(*formula, *collection.shaper_face(*stix), collection.face(*stix).units_per_em);
            expect(in_modern.empty() && in_stix.empty()) << latex << ": " << in_modern << " / " << in_stix;
            same += in_modern.empty() && in_stix.empty();
        }
        std::println("  through MathML Core and back: {} of {} formulas the same ({} bytes of MathML, its TeX annotation in them)", same, corpus.size(), bytes);
    };
}};
