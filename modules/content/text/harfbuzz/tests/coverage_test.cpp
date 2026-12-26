// mlibs.text.math against KaTeX's own list of what it supports (tests/data/katex: KaTeX 0.19.1's
// support_table.txt and supported.txt, unchanged): each function KaTeX supports read through `parse` by the
// table's own example (or by its name where the table gives none) and laid out in Latin Modern Math, the share,
// and what is not done yet by kind, each with what refused it — the order the gaps are closed in (the completion
// plan's ML3). Four the table names without an example take arguments; the example used is written below. The
// functions KaTeX lists as not supported, and those that need one of its extensions (mhchem), are not counted.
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

std::string read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// Markdown's escapes undone: a backslash before punctuation is that punctuation.
std::string unescaped(std::string_view text) {
    std::string out;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] == '\\' && at + 1 < text.size() && std::ispunct(static_cast<unsigned char>(text[at + 1]))) ++at;
        out.push_back(text[at]);
    }
    return out;
}

// HTML's entities the table uses, as their characters.
std::string decoded(std::string text) {
    for (const auto& [entity, character] : {std::pair{"&#124;", "|"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&nbsp;", " "}, {"&amp;", "&"}}) {
        for (std::size_t at = text.find(entity); at != std::string::npos; at = text.find(entity, at))
            text.replace(at, std::string_view(entity).size(), character), at += std::string_view(character).size();
    }
    return text;
}

// Examples for the functions the table names without one that cannot stand alone (they take arguments).
constexpr std::array<std::pair<std::string_view, std::string_view>, 4> examples_given_here{{
    {R"(\let)", R"(\let\foo=\alpha \foo^2)"},
    {R"(\futurelet)", R"(\futurelet\next\relax x)"},
    {R"(\expandafter)", R"(\def\b{{x}{y}}\expandafter\frac\b)"},
    {R"(\long)", R"(\long\def\foo#1{#1^2}\foo{x})"},
}};

struct Function {
    std::string name;   // as LaTeX writes it: \frac, \!, &
    std::string probe;  // the formula it is read in
    std::string kind;   // supported.txt's section, or "other"
};

// The cells of a table's row, split at its bars (not at an escaped one).
std::vector<std::string> cells(std::string_view line) {
    std::vector<std::string> out;
    std::string cell;
    for (std::size_t at = 1; at < line.size(); ++at) {
        if (line[at] == '|' && line[at - 1] != '\\') {
            out.push_back(cell), cell.clear();
            continue;
        }
        cell.push_back(line[at]);
    }
    return out;
}

// The kinds of supported.txt: each function by the first section (## or ###) it is named under.
std::string kind_of(std::string_view sections, std::string_view name) {
    std::string kind = "other", current;
    std::size_t line_start = 0;
    while (line_start < sections.size()) {
        const std::size_t line_end = std::min(sections.find('\n', line_start), sections.size());
        const std::string_view line = sections.substr(line_start, line_end - line_start);
        if (line.starts_with("## ")) current = std::string(line.substr(3));
        else if (line.starts_with("### ") && !current.empty())
            current = current.substr(0, current.find(" / ")) + " / " + std::string(line.substr(4));
        else if (!current.empty() && name.size() > 1) {
            for (std::size_t at = line.find(name); at != std::string_view::npos; at = line.find(name, at + 1)) {
                const std::size_t after = at + name.size();
                const bool word = std::isalpha(static_cast<unsigned char>(name.back()));
                if (!word || after >= line.size() || !std::isalpha(static_cast<unsigned char>(line[after]))) return current;
            }
        }
        line_start = line_end + 1;
    }
    return kind;
}

template <typename Item>
bool same_items(const std::vector<Item>& one, const std::vector<Item>& other) {
    return one.size() == other.size() && (one.empty() || std::memcmp(one.data(), other.data(), one.size() * sizeof(Item)) == 0);
}
bool same_layout(const math::Layout& one, const math::Layout& other) {
    return same_items(one.glyphs, other.glyphs) && same_items(one.rules, other.rules) && same_items(one.nodes, other.nodes);
}

}  // namespace

static UTest coverage{
    "text.math.coverage", [] {
        "what KaTeX supports, read and laid out by the table's examples: the share, and the gaps by kind"_test = [] {
            const std::string table = read(here() / "data" / "katex" / "support_table.txt"), sections = read(here() / "data" / "katex" / "supported.txt");
            if (table.empty())
                skip("tests/data is not reachable here (no host file system: the Web)");
            text::FontCollection fonts{text::harfbuzz::shaper()};
            const auto face = fonts.add_file(here().parent_path().parent_path() / "fonts" / "math" / "latinmodern-math.otf");
            expect(fatal(face.has_value())) << (face ? "" : face.error());
            const text::ShaperFace* shaper_face = fonts.shaper_face(*face);
            const std::uint32_t units = fonts.face(*face).units_per_em;
            std::vector<Function> functions;
            std::size_t refused_by_katex = 0, extension = 0;
            std::size_t line_start = 0;
            while (line_start < table.size()) {
                const std::size_t line_end = std::min(table.find('\n', line_start), table.size());
                const std::string_view line = std::string_view(table).substr(line_start, line_end - line_start);
                line_start = line_end + 1;
                if (!line.starts_with('|') || line.starts_with("|:") || line.starts_with("|Symbol"))
                    continue;
                auto row = cells(line);
                row.resize(3);
                std::string said = row[1] + row[2];
                std::ranges::transform(said, said.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (said.contains("not supported")) {
                    ++refused_by_katex;
                    continue;
                }
                if (said.contains("requires an [extension]")) {
                    ++extension;
                    continue;
                }
                Function function{.name = unescaped(row[0])};
                // The example between its dollars (one each side, or two for display math).
                const auto first = row[1].find('$'), last = row[1].rfind('$');
                function.probe = first != std::string::npos && last > first ? decoded(row[1].substr(first + 1, last - first - 1)) : function.name;
                if (function.probe.size() >= 2 && function.probe.front() == '$' && function.probe.back() == '$')
                    function.probe = function.probe.substr(1, function.probe.size() - 2);
                // The table gives no example for some that take arguments; one each, as KaTeX reads it.
                for (const auto& [name, example] : examples_given_here)
                    if (function.name == name && function.probe == name) function.probe = example;
                for (std::size_t at = function.probe.find("\\VERT"); at != std::string::npos; at = function.probe.find("\\VERT", at))
                    function.probe.replace(at, 5, "|");
                function.kind = kind_of(sections, function.name);
                functions.push_back(std::move(function));
            }
            std::map<std::string, std::pair<std::size_t, std::vector<std::string>>> by_kind;  // read, and the names not read
            std::size_t read_count = 0, through = 0;
            for (const auto& function : functions) {
                const auto formula = math::parse(function.probe);
                const auto placed = formula ? math::layout(*formula, *shaper_face, units, {.size = 1})
                                            : std::expected<math::Layout, math::LayoutError>(std::unexpected(math::LayoutError{}));
                const bool read_it = formula && placed;
                read_count += read_it;
                // And through MathML Core and back (ML20): the same bytes written again, the same layout.
                if (read_it) {
                    const std::string written = math::to_mathml(*formula);
                    const auto again = math::from_mathml(written);
                    const auto replaced = again ? math::layout(*again, *shaper_face, units, {.size = 1})
                                                : std::expected<math::Layout, math::LayoutError>(std::unexpected(math::LayoutError{}));
                    const bool same = again && math::to_mathml(*again) == written && replaced && same_layout(*placed, *replaced);
                    through += same;
                    expect(same) << function.name << " (" << function.probe << ") through MathML" << (again ? "" : ": " + again.error().what);
                }
                auto& [read_of_kind, missing] = by_kind[function.kind];
                if (read_it)
                    ++read_of_kind;
                else  // the name and why: what the reader or the layout refused
                    missing.push_back(std::format("{} ({})", function.name, formula ? placed.error().what : formula.error().what));
            }
            const double share = static_cast<double>(read_count) / static_cast<double>(functions.size());
            std::println("  KaTeX's table: {} functions it supports ({} it does not, {} by an extension, not counted); read and laid out here {} ({:.1f} %)",
                         functions.size(), refused_by_katex, extension, read_count, 100 * share);
            // The gaps by kind, the largest first: the order they are closed in.
            std::vector<std::pair<std::string, std::pair<std::size_t, std::vector<std::string>>>> kinds(by_kind.begin(), by_kind.end());
            std::ranges::stable_sort(kinds, [](const auto& one, const auto& other) { return one.second.second.size() > other.second.second.size(); });
            for (const auto& [kind, counts] : kinds) {
                const auto& [read_of_kind, missing] = counts;
                std::string some;
                for (std::size_t at = 0; at < missing.size(); ++at)
                    some += (at ? "; " : "") + missing[at];
                std::println("  {:<44} {:>4} of {:>4} read; not yet: {}", kind, read_of_kind, read_of_kind + missing.size(), some);
            }
            expect(eq(functions.size(), std::size_t{1009})) << "the table as it is pinned";
            // A ratchet: the share may only grow (the plan's goal: 95 %).
            expect(ge(read_count, std::size_t{968}));
            std::println("  through MathML Core and back, the same: {} of the {} read", through, read_count);
        };
    }};
