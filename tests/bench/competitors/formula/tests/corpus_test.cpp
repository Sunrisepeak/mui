// The formula corpus's pictures beside MathJax's (EV7): the 278 formulas of mlibs.text's corpus
// (modules/content/text/harfbuzz/tests/data/formulas/corpus.txt), each set by mlibs.text in Latin Modern Math and drawn
// at 48 pixels an em beside MathJax 3.2.2's SVG of it (tests/data/mathjax.jsonl, written by ../js/mathjax.mjs: its TeX
// fonts, its spacing) on the same baseline; the share of either picture's ink the other has within two pixels.
// MathJax is the field's renderer, not a truth: where it departs from TeX (an array's outer column space, which TeX
// and XeTeX set and MathJax does not) the pictures differ and ours is TeX's (mlibs.text's formula_test holds the
// boxes beside XeTeX's). Side by side, not a bar: the numbers move only with a cause.
import std;
import mcpplibs.mtest;
import hanim.math;
import mlibs.text;
import mlibs.text.harfbuzz;
import showcase.bench.formula;

using namespace mcpplibs::mtest;
namespace formula = showcase::bench::formula;

namespace {
std::filesystem::path here() { return std::filesystem::path(std::source_location::current().file_name()).parent_path(); }
std::vector<std::string> lines_of(const std::filesystem::path& file) {
    std::vector<std::string> out;
    std::ifstream in(file, std::ios::binary);
    for (std::string line; std::getline(in, line);)
        if (!line.empty()) out.push_back(line);
    return out;
}
}  // namespace

UTest cases{"showcase.bench.formula", [] {
    "the corpus's pictures beside MathJax's: every formula drawn on one baseline, the ink compared"_test = [] {
        const auto corpus = lines_of(here() / ".." / ".." / ".." / ".." / ".." / "modules" / "content" / "text" / "harfbuzz" / "tests" / "data" / "formulas" / "corpus.txt");
        const auto answers = lines_of(here() / "data" / "mathjax.jsonl");
        if (corpus.empty()) skip("the corpus is not reachable here (no host file system)");
        expect(fatal(corpus.size() >= 200 && answers.size() == corpus.size())) << corpus.size() << " formulas, " << answers.size() << " answers";
        mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
        const auto file = mlibs::text::FontCollection::default_file("latinmodern-math.otf");
        expect(fatal(file.has_value()));
        const auto face = fonts.add_file(*file);
        expect(fatal(face.has_value()));
        const auto first = formula::beside_mathjax(corpus, answers, {&fonts, *face});
        expect(fatal(first.has_value())) << (first ? "" : first.error());
        const auto again = formula::beside_mathjax(corpus, answers, {&fonts, *face});
        expect(again && again->agreements == first->agreements) << "the same pictures each time";
        std::println("beside MathJax ({} formulas): ink within 0.04 em, mean {:.4f}, median {:.4f}, worst {:.4f}", first->agreements.size(), first->mean,
                     first->median, first->worst);
        for (std::size_t at = 0; at < 8 && at < first->farthest.size(); ++at)
            std::println("  {:.4f}  {}", first->farthest[at].first, corpus[first->farthest[at].second]);
        // Measured 2026-12-21; moves only with a cause, said where it moves.
        expect(first->mean >= 0.8413 && first->median >= 0.9363) << first->mean << " / " << first->median;
    };
}};
