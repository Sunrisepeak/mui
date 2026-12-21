// showcase.bench.formula — the formula corpus's pictures beside MathJax's (EV7): each formula set by mlibs.text in
// Latin Modern Math and drawn at 48 pixels an em, MathJax's SVG (js/mathjax.mjs: its TeX fonts) drawn at the same size
// on the same baseline, and each picture's ink (coverage of half or more) compared: the share of either picture's ink
// that the other has within two pixels (0.04 em). What omui-bench-formula --corpus prints and draws, and what its
// test holds.
export module showcase.bench.formula;

import std;
import hanim.math;

export namespace showcase::bench::formula {

// One formula's two pictures on one baseline, and how far their ink agrees.
struct Pictured {
    double agreement = 0;
    int across = 0, down = 0;
    std::vector<bool> ours, theirs;
};

// `answer` is MathJax's line for the formula: {"svg", "width", "height", "depth"} (ems).
[[nodiscard]] std::expected<Pictured, std::string> picture(std::string_view latex, const hanim::math::FormulaFont& font, std::string_view answer);

struct Corpus {
    std::vector<double> agreements;  // in the corpus's order
    double mean = 0, median = 0, worst = 0;
    std::vector<std::pair<double, std::size_t>> farthest;  // the least agreements first, with their lines
    std::vector<Pictured> pictures;  // when kept
};

// Every formula of `corpus` beside MathJax's answer of the same line.
[[nodiscard]] std::expected<Corpus, std::string> beside_mathjax(std::span<const std::string> corpus, std::span<const std::string> answers,
                                                                const hanim::math::FormulaFont& font, bool keep_pictures = false);

// The pictures overlaid, forty to a sheet (DIR/formula-corpus-<n>.png: ours blue, MathJax's red, both black).
[[nodiscard]] std::expected<void, std::string> write_sheets(const Corpus& corpus, const std::filesystem::path& directory);

// The comparison as omui-bench-formula runs it: the files read, one JSON line printed, the sheets written when asked.
int corpus_beside_mathjax(const std::filesystem::path& corpus_file, const std::filesystem::path& mathjax_file, const std::filesystem::path& sheets,
                          const hanim::math::FormulaFont& font);

}  // namespace showcase::bench::formula
