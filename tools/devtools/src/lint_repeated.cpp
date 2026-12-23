// repeated (D-431): one implementation standing in two files, word for word. Read are the words of implementation
// alone, the function bodies with their heads and the initialisers: imports, what stands directly in a class
// (declarations), comments, generated files, tests and examples are not.
module mlibs.devtools.lint;

import std;
import mcpplibs.os;
import :tree;

namespace mlibs::devtools::lint {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t least_words = 100;
constexpr std::string_view repeat_marker = "REPEAT-OK:";
// What is there now: said and not counted until the convergence has removed it (closing design §19).
constexpr std::string_view known_until = "the convergence of closing design §19";
constexpr std::array<std::string_view, 5> suffixes{".cpp", ".cppm", ".ixx", ".slang", ".js"};
constexpr std::array<std::string_view, 6> no_implementation{"tests", "cts", "bench", "testing", "generated", "examples"};

struct Word {
    std::string_view text;
    std::uint32_t line = 0;
};

bool name_begins(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_'; }
bool name_goes_on(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

// The words of a source: names, numbers, texts (a whole literal each) and signs; comments and preprocessor lines
// are none.
std::vector<Word> words_of(std::string_view source) {
    std::vector<Word> out;
    std::uint32_t line = 1;
    bool fresh = true;  // nothing but space on this line yet
    std::size_t at = 0;
    const std::size_t size = source.size();
    const auto lines_in = [&](std::size_t from, std::size_t to) {
        for (std::size_t index = from; index < to; ++index)
            if (source[index] == '\n') ++line;
    };
    while (at < size) {
        const char c = source[at];
        if (c == '\n') {
            ++line, ++at, fresh = true;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(c)) != 0) {
            ++at;
            continue;
        }
        if (source.substr(at).starts_with("//") || (c == '#' && fresh)) {
            const auto end = source.find('\n', at);
            at = end == std::string_view::npos ? size : end;
            continue;
        }
        fresh = false;
        if (source.substr(at).starts_with("/*")) {
            auto end = source.find("*/", at + 2);
            end = end == std::string_view::npos ? size : end + 2;
            lines_in(at, end);
            at = end;
            continue;
        }
        const std::size_t begin = at;
        const std::uint32_t began = line;
        if (name_begins(c)) {
            while (at < size && name_goes_on(source[at])) ++at;
            const auto name = source.substr(begin, at - begin);
            if (at < size && source[at] == '"' && name.ends_with('R')) {  // a raw text: R"delim( … )delim"
                const auto open = source.find('(', at + 1);
                std::size_t end = size;
                if (open != std::string_view::npos) {
                    const std::string closing = std::format("){}\"", source.substr(at + 1, open - at - 1));
                    const auto close = source.find(closing, open + 1);
                    end = close == std::string_view::npos ? size : close + closing.size();
                }
                lines_in(at, end);
                at = end;
            }
        } else if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
            while (at < size && (name_goes_on(source[at]) || source[at] == '.' || source[at] == '\'')) ++at;
        } else if (c == '"' || c == '\'' || c == '`') {
            ++at;
            while (at < size && source[at] != c && (c == '`' || source[at] != '\n')) at += source[at] == '\\' ? 2 : 1;
            at = std::min(at + 1, size);
            lines_in(begin, at);
        } else {
            at += source.substr(at).starts_with("::") || source.substr(at).starts_with("->") ? 2 : 1;
        }
        out.push_back({source.substr(begin, at - begin), began});
    }
    return out;
}

// A statement's words as far as they say what a `{` opens: a namespace, a class or a body.
char opened_by(std::span<const Word> statement) {
    int depth = 0;
    bool namespaced = false, classed = false, assigned = false;
    for (const Word& word : statement) {
        const std::string_view text = word.text;
        if (text == "(" || text == "[" || text == "<") ++depth;
        else if (text == ")" || text == "]" || text == ">") --depth;
        else if (depth <= 0) {
            namespaced |= text == "namespace";
            classed |= text == "class" || text == "struct" || text == "union" || text == "enum";
            assigned |= text == "=";
        }
    }
    const std::size_t length = statement.size() - 1;  // without the `{`
    if (namespaced || (length == 1 && statement.front().text == "export") || (length == 2 && statement.front().text == "extern")) return 'n';
    const auto closes = [&](std::size_t back) { return statement.size() > back && statement[statement.size() - 1 - back].text == ")"; };
    return classed && !assigned && !closes(1) ? 'c' : 'f';
}

// The words of a file's implementation, one definition after the other: copied definitions standing together are one run.
std::vector<Word> implementation(std::span<const Word> words) {
    std::vector<Word> out;
    std::vector<char> open;  // 'n' a namespace, 'c' a class, 'f' a body or an initialiser
    std::size_t bodies = 0, start = 0;
    for (std::size_t at = 0; at < words.size(); ++at) {
        const std::string_view text = words[at].text;
        if (bodies > 0) {
            out.push_back(words[at]);
            if (text == "{") {
                open.push_back('f'), ++bodies;
            } else if (text == "}") {
                open.pop_back(), --bodies;
                start = at + 1;
            }
            continue;
        }
        const auto statement = words.subspan(start, at + 1 - start);
        if (text == ";") {
            const std::string_view first = statement.front().text;
            const bool declares = first == "using" || first == "import" || first == "export" || first == "module" || first == "typedef";
            if ((open.empty() || open.back() == 'n') && !declares && std::ranges::any_of(statement, [](const Word& word) { return word.text == "="; }))
                out.append_range(statement);
            start = at + 1;
        } else if (text == "{") {
            const char kind = opened_by(statement);
            open.push_back(kind);
            if (kind == 'f') out.append_range(statement), ++bodies;
            start = at + 1;
        } else if (text == "}") {
            if (!open.empty()) open.pop_back();
            start = at + 1;
        } else if (text == ":" && statement.size() == 2 &&
                   (statement.front().text == "public" || statement.front().text == "private" || statement.front().text == "protected")) {
            start = at + 1;
        }
    }
    return out;
}

struct Source {
    std::string path, text;
    std::vector<Word> words;
    std::vector<std::uint32_t> ids;  // each word's number, the same word the same everywhere
};

// The lines `first` … `last` of a text.
std::string_view lines_between(std::string_view text, std::uint32_t first, std::uint32_t last) {
    std::size_t at = 0;
    for (std::uint32_t line = 1; line < first && at < text.size(); ++line) {
        const auto end = text.find('\n', at);
        at = end == std::string_view::npos ? text.size() : end + 1;
    }
    std::size_t end = at;
    for (std::uint32_t line = first; line <= last && end < text.size(); ++line) {
        const auto next = text.find('\n', end);
        end = next == std::string_view::npos ? text.size() : next + 1;
    }
    return text.substr(at, end - at);
}

struct Window {
    std::uint64_t hash;
    std::uint32_t file, at;
    auto operator<=>(const Window&) const = default;
};

struct Run {
    std::uint32_t words, first, first_at, second, second_at;
};

}  // namespace

std::vector<Problem> check_repeated(const fs::path& root, const Repeats& repeats) {
    std::vector<Source> sources;
    for (std::string& path : every_file(root)) {
        if (!std::ranges::any_of(suffixes, [&](std::string_view suffix) { return path.ends_with(suffix); })) continue;
        bool skipped = false;
        for (const auto part : std::views::split(path, '/')) skipped |= std::ranges::contains(no_implementation, std::string_view(part.begin(), part.end()));
        if (!skipped) sources.push_back({.path = std::move(path)});
    }
    const std::size_t workers = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, 32);
    {
        std::atomic<std::size_t> next{0};
        std::vector<std::jthread> threads;
        for (std::size_t worker = 0; worker < workers; ++worker)
            threads.emplace_back([&] {
                for (std::size_t index = next++; index < sources.size(); index = next++) {
                    Source& source = sources[index];
                    auto text = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(source.path));
                    if (!text) continue;
                    source.text = std::move(*text);
                    const std::string_view head = std::string_view(source.text).substr(0, 400);
                    if (head.contains("Generated by") || head.contains("do not edit")) continue;
                    source.words = implementation(words_of(source.text));
                }
            });
    }

    // Each word's number, and every window of the least length by what it holds.
    std::unordered_map<std::string_view, std::uint32_t> numbers;
    constexpr std::uint64_t base = 1099511628211ull + 2;
    std::uint64_t leading = 1;
    for (std::size_t power = 1; power < least_words; ++power) leading *= base;
    std::vector<Window> windows;
    for (std::uint32_t file = 0; file < sources.size(); ++file) {
        Source& source = sources[file];
        source.ids.reserve(source.words.size());
        for (const Word& word : source.words) source.ids.push_back(numbers.try_emplace(word.text, static_cast<std::uint32_t>(numbers.size())).first->second);
        std::uint64_t hash = 0;
        for (std::uint32_t at = 0; at < source.ids.size(); ++at) {
            if (at >= least_words) hash -= leading * source.ids[at - least_words];
            hash = hash * base + source.ids[at];
            if (at + 1 >= least_words) windows.push_back({hash, file, at + 1 - static_cast<std::uint32_t>(least_words)});
        }
    }
    std::ranges::sort(windows);

    // A run is read from where two files begin to be alike to where they stop.
    std::vector<Run> runs;
    const auto read = [&](const Window& one, const Window& other) {
        if (one.file == other.file) return;
        const auto &first = sources[one.file].ids, &second = sources[other.file].ids;
        if (one.at > 0 && other.at > 0 && first[one.at - 1] == second[other.at - 1]) return;  // read from further back
        std::uint32_t length = 0;
        while (one.at + length < first.size() && other.at + length < second.size() && first[one.at + length] == second[other.at + length]) ++length;
        if (length >= least_words) runs.push_back({length, one.file, one.at, other.file, other.at});
    };
    for (std::size_t from = 0, to = 0; from < windows.size(); from = to) {
        while (to < windows.size() && windows[to].hash == windows[from].hash) ++to;
        // Very many places: each beside the first alone, or the pairs grow with their square.
        const std::size_t firsts = to - from > 64 ? from + 1 : to;
        for (std::size_t one = from; one < firsts; ++one)
            for (std::size_t other = one + 1; other < to; ++other) read(windows[one], windows[other]);
    }

    // The longest first; one that lies mostly in another of the same two files says nothing more (a table alike itself).
    std::ranges::sort(runs, [](const Run& a, const Run& b) {
        return std::tie(b.words, a.first, a.second, a.first_at, a.second_at) < std::tie(a.words, b.first, b.second, b.first_at, b.second_at);
    });
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<Run>> said;
    std::vector<Problem> problems;
    for (const Run& run : runs) {
        auto& of_pair = said[{run.first, run.second}];
        const auto mostly = [&](std::uint32_t at, std::uint32_t there, std::uint32_t length) {
            const std::uint32_t low = std::max(at, there), high = std::min(at + run.words, there + length);
            return high > low && 2 * (high - low) > run.words;
        };
        if (std::ranges::any_of(of_pair, [&](const Run& kept) { return mostly(run.first_at, kept.first_at, kept.words) || mostly(run.second_at, kept.second_at, kept.words); }))
            continue;
        of_pair.push_back(run);
        const Source &first = sources[run.first], &second = sources[run.second];
        const auto between = [&](const std::pair<std::string, std::string>& two) {
            return (first.path.starts_with(two.first) && second.path.starts_with(two.second)) ||
                   (first.path.starts_with(two.second) && second.path.starts_with(two.first));
        };
        if (std::ranges::any_of(repeats.except, between)) continue;
        const auto span = [&](const Source& source, std::uint32_t at) {
            return std::pair{source.words[at].line, source.words[at + run.words - 1].line};
        };
        const auto [from, to] = span(first, run.first_at);
        const auto [there_from, there_to] = span(second, run.second_at);
        const std::string_view here = lines_between(first.text, from, to);
        if (here.contains(repeat_marker) || lines_between(second.text, there_from, there_to).contains(repeat_marker)) continue;
        const std::string owner = repeats.owner ? repeats.owner(here) : std::string();
        problems.push_back({"repeated", std::format("{}:{}-{}", first.path, from, to),
                            std::format("{} words alike {}:{}-{}: one implementation, its owner's, and the other calls it (D-431); "
                                        "a deliberate one says `{} reason` on a line of the run{}{}",
                                        run.words, second.path, there_from, there_to, repeat_marker, owner.empty() ? "" : "; ", owner),
                            std::string(known_until)});
    }
    return problems;
}

}  // namespace mlibs::devtools::lint
