// showcase.bench.formula: the corpus's pictures beside MathJax's (corpus.cppm).
module showcase.bench.formula;

import std;
import mlibs.quote;
import hanim.math;
import hanim.svg;
import mlibs.geom;
import mlibs.image;
import mlibs.json;
import mrender.raster;
import mrender.vector;

namespace showcase::bench::formula {

namespace {

// The ink of a drawing: a pixel whose coverage is half or more.
std::vector<bool> ink_of(const mrender::DisplayList& list, int across, int down) {
    mrender::CpuRenderer renderer;
    mrender::raster::Surface surface(across, down);
    (void)renderer.render(list, surface, {}, {.background = mlibs::geom::Color{0, 0, 0, 0}});
    const auto bytes = surface.bytes();
    std::vector<bool> out(static_cast<std::size_t>(across) * static_cast<std::size_t>(down));
    for (std::size_t at = 0; at < out.size(); ++at) out[at] = bytes[at * 4 + 3] >= 128;
    return out;
}

}  // namespace

std::expected<Pictured, std::string> picture(std::string_view latex, const hanim::math::FormulaFont& font, std::string_view answer_line) {
    const auto parsed = mlibs::json::Document::parse(answer_line, "mathjax.jsonl");
    if (!parsed || !parsed->root().is_object()) return std::unexpected(std::string("MathJax's answer is not JSON"));
    const auto answer = parsed->root();
    const std::string svg = answer["svg"].text().value_or("");
    const double width_em = answer["width"].number().value_or(0), height_em = answer["height"].number().value_or(0),
                 depth_em = answer["depth"].number().value_or(0);
    constexpr double em = 48, pad = 8;
    auto set = hanim::math::typeset(latex, font, {.size = em, .origin = {0, 0}, .ink = {1, 1, 1, 1}, .outline = 0});
    if (!set) return std::unexpected(std::string("not set"));
    const double up = std::max<double>(set->layout.ascent, height_em * em), below = std::max<double>(std::abs(set->layout.descent), depth_em * em);
    Pictured out;
    out.across = static_cast<int>(std::ceil(2 * pad + std::max<double>(set->layout.width, width_em * em)));
    out.down = static_cast<int>(std::ceil(2 * pad + up + below));
    const double baseline = pad + up;
    mrender::DisplayList ours;
    {
        auto placed = hanim::math::placed_at(std::move(*set), {pad, baseline});
        if (auto drawn = hanim::svg::draw(hanim::svg::Imported{.object = placed.object}, ours); !drawn) return std::unexpected(drawn.error());
    }
    // MathJax's SVG in a viewport of its box at this size, placed on the same baseline.
    std::string inner(svg);
    const auto open_end = inner.find('>');
    if (open_end == std::string::npos) return std::unexpected(std::string("MathJax gave no SVG"));
    std::string root = inner.substr(0, open_end);
    const auto set_attribute = [&](std::string_view name, std::string value) {
        const auto at = root.find(std::format(" {}=\"", name));
        if (at == std::string::npos) return;
        const auto end = root.find('"', at + name.size() + 3);
        root.replace(at, end - at + 1, std::format(" {}=\"{}\"", name, value));
    };
    set_attribute("width", std::format("{:.4f}", width_em * em));
    set_attribute("height", std::format("{:.4f}", (height_em + depth_em) * em));
    set_attribute("style", "");
    const std::string wrapped = std::format(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="{}" height="{}"><g transform="translate({:.4f} {:.4f})">{}{}</g></svg>)svg",
                                            out.across, out.down, pad, baseline - height_em * em, root, inner.substr(open_end));
    const auto document = mlibs::svg::read(wrapped, "mathjax.svg");
    if (!document) return std::unexpected(std::format("MathJax's SVG: {}", (document.error().empty() ? std::string("unread") : document.error().front().text())));
    const auto imported = hanim::svg::to_object(*document);
    mrender::DisplayList theirs;
    if (auto drawn = hanim::svg::draw(imported, theirs); !drawn) return std::unexpected(drawn.error());
    out.ours = ink_of(ours, out.across, out.down);
    out.theirs = ink_of(theirs, out.across, out.down);
    // Ink agrees where the other picture has ink within two pixels (0.04 em): two faces of one design draw a stroke a
    // pixel apart, which a pixel-for-pixel count would call a disagreement.
    constexpr int near = 2;
    const auto within = [&](const std::vector<bool>& other, int x, int y) {
        for (int dy = -near; dy <= near; ++dy)
            for (int dx = -near; dx <= near; ++dx) {
                const int nx = x + dx, ny = y + dy;
                if (nx < 0 || ny < 0 || nx >= out.across || ny >= out.down) continue;
                if (other[static_cast<std::size_t>(ny) * static_cast<std::size_t>(out.across) + static_cast<std::size_t>(nx)]) return true;
            }
        return false;
    };
    std::size_t matched = 0, inked = 0;
    for (int y = 0; y < out.down; ++y)
        for (int x = 0; x < out.across; ++x) {
            const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(out.across) + static_cast<std::size_t>(x);
            if (out.ours[at]) ++inked, matched += within(out.theirs, x, y);
            if (out.theirs[at]) ++inked, matched += within(out.ours, x, y);
        }
    out.agreement = inked ? static_cast<double>(matched) / static_cast<double>(inked) : 1;
    return out;
}

std::expected<Corpus, std::string> beside_mathjax(std::span<const std::string> corpus, std::span<const std::string> answers,
                                                  const hanim::math::FormulaFont& font, bool keep_pictures) {
    if (corpus.empty() || answers.size() != corpus.size())
        return std::unexpected(std::format("{} formulas and {} of MathJax's answers", corpus.size(), answers.size()));
    Corpus out;
    for (std::size_t at = 0; at < corpus.size(); ++at) {
        auto pictured = picture(corpus[at], font, answers[at]);
        if (!pictured) return std::unexpected(std::format("`{}`: {}", corpus[at], pictured.error()));
        out.agreements.push_back(pictured->agreement);
        out.farthest.emplace_back(pictured->agreement, at);
        if (keep_pictures) out.pictures.push_back(std::move(*pictured));
    }
    std::ranges::sort(out.farthest);
    auto sorted = out.agreements;
    std::ranges::sort(sorted);
    double sum = 0;
    for (const double one : out.agreements) sum += one;
    out.mean = sum / static_cast<double>(out.agreements.size());
    out.median = sorted[sorted.size() / 2];
    out.worst = sorted.front();
    return out;
}

std::expected<void, std::string> write_sheets(const Corpus& corpus, const std::filesystem::path& directory) {
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    constexpr std::size_t per_sheet = 40;
    const auto& kept = corpus.pictures;
    for (std::size_t first = 0, sheet = 1; first < kept.size(); first += per_sheet, ++sheet) {
        const std::size_t last = std::min(kept.size(), first + per_sheet);
        int across = 0, down = 0;
        for (std::size_t at = first; at < last; ++at) across = std::max(across, kept[at].across), down += kept[at].down;
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(across) * static_cast<std::size_t>(down) * 4, 255);
        int top = 0;
        for (std::size_t at = first; at < last; ++at) {
            const auto& one = kept[at];
            for (int y = 0; y < one.down; ++y)
                for (int x = 0; x < one.across; ++x) {
                    const std::size_t from = static_cast<std::size_t>(y) * static_cast<std::size_t>(one.across) + static_cast<std::size_t>(x);
                    const std::size_t to = (static_cast<std::size_t>(top + y) * static_cast<std::size_t>(across) + static_cast<std::size_t>(x)) * 4;
                    const bool mine = one.ours[from], theirs = one.theirs[from];
                    if (mine && theirs) pixels[to] = pixels[to + 1] = pixels[to + 2] = 0;
                    else if (mine) pixels[to] = 0, pixels[to + 1] = 90, pixels[to + 2] = 255;
                    else if (theirs) pixels[to] = 230, pixels[to + 1] = 40, pixels[to + 2] = 40;
                }
            top += one.down;
            if (top < down)
                for (int x = 0; x < across; ++x) pixels[(static_cast<std::size_t>(top - 1) * static_cast<std::size_t>(across) + static_cast<std::size_t>(x)) * 4 + 1] = 200;
        }
        const mlibs::image::View view{pixels.data(), across, down, across * 4, mlibs::image::Alpha::premultiplied};
        if (auto saved = mlibs::image::save_png(directory / std::format("formula-corpus-{}.png", sheet), view); !saved) return std::unexpected(saved.error());
    }
    return {};
}

int corpus_beside_mathjax(const std::filesystem::path& corpus_file, const std::filesystem::path& mathjax_file, const std::filesystem::path& sheets,
                          const hanim::math::FormulaFont& font) {
    const auto lines_of = [](const std::filesystem::path& file) {
        std::vector<std::string> out;
        std::ifstream in(file, std::ios::binary);
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) out.push_back(line);
        return out;
    };
    const auto corpus = lines_of(corpus_file), answers = lines_of(mathjax_file);
    const auto result = beside_mathjax(corpus, answers, font, !sheets.empty());
    if (!result) {
        std::println(std::cerr, "omui-bench-formula: {}", result.error());
        return 1;
    }
    const auto share_above = [&](double bar) {
        return static_cast<double>(std::ranges::count_if(result->agreements, [&](double one) { return one >= bar; })) /
               static_cast<double>(result->agreements.size());
    };
    std::string farthest;
    for (std::size_t at = 0; at < std::min<std::size_t>(5, result->farthest.size()); ++at)
        farthest += std::format("{}{{\"latex\":{},\"agreement\":{:.4f}}}", at ? "," : "", mlibs::quote::json(corpus[result->farthest[at].second]),
                                result->farthest[at].first);
    std::println(R"({{"scene":"formula-corpus","formulas":{},"mean_ink_agreement":{:.4f},"median_ink_agreement":{:.4f},"worst_ink_agreement":{:.4f},"share_at_least_0_8":{:.4f},"share_at_least_0_9":{:.4f},"farthest":[{}]}})",
                 result->agreements.size(), result->mean, result->median, result->worst, share_above(0.8), share_above(0.9), farthest);
    if (sheets.empty()) return 0;
    if (auto written = write_sheets(*result, sheets); !written) {
        std::println(std::cerr, "omui-bench-formula: {}", written.error());
        return 1;
    }
    return 0;
}

}  // namespace showcase::bench::formula
