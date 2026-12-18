module oweb.shell;

import std;
import mlibs.json;
import omui.core;

// The site's index and its query (0.1.0 plan ST5): one index made from every page's tree, one function that answers
// a query over it — the builder's command (`site.search`) and the page's own search box call the same one, so a
// person and an agent asking for the same words are answered with the same sections.
namespace oweb::shell {

std::string search_json(std::span<const Section> sections) {
    using omui::Value;
    Value::List list;
    for (const Section& section : sections) {
        Value::List trail;
        for (const std::string& above : section.trail) trail.emplace_back(above);
        list.push_back(Value{}.set("route", section.route).set("anchor", section.anchor).set("title", section.title).set("trail", Value(std::move(trail))).set("text", section.text));
    }
    return Value{}.set("$format", "search@1").set("sections", Value(std::move(list))).json() + "\n";
}

namespace {

// A query's and a text's words: runs of letters and digits, lower case; each character outside ASCII a word of its
// own beside its neighbour (two in a row), so text written without spaces matches by characters in a row.
struct Words {
    std::vector<std::string> latin;   // "install", "omui"
    std::vector<std::string> joined;  // "安装", "装第"
    std::vector<std::string> dotted;  // "site.search": a name written with dots is one term
};

Words words_of(std::string_view text) {
    Words out;
    std::string run, name;
    std::string previous;  // the character outside ASCII just before
    const auto end_run = [&] {
        if (!run.empty()) out.latin.push_back(std::move(run));
        run.clear();
    };
    const auto end_name = [&] {
        if (name.contains('.')) out.dotted.push_back(std::move(name));
        name.clear();
    };
    for (std::size_t at = 0; at < text.size();) {
        const auto byte = static_cast<unsigned char>(text[at]);
        if (byte < 0x80) {
            previous.clear();
            if (std::isalnum(byte)) {
                run += static_cast<char>(std::tolower(byte));
                name += static_cast<char>(std::tolower(byte));
            } else if (byte == '.' && !run.empty() && at + 1 < text.size() && std::isalnum(static_cast<unsigned char>(text[at + 1]))) {
                end_run();  // a dot between letters joins them into a name (site.search), its parts words still
                name += '.';
            } else {
                end_run();
                end_name();
            }
            ++at;
            continue;
        }
        end_run();
        end_name();
        std::size_t length = byte >= 0xF0 ? 4 : byte >= 0xE0 ? 3 : 2;
        length = std::min(length, text.size() - at);
        const std::string character(text.substr(at, length));
        if (!previous.empty()) out.joined.push_back(previous + character);
        previous = character;
        at += length;
    }
    end_run();
    end_name();
    return out;
}

enum class Kind : std::uint8_t { latin, joined, dotted };

// How often a term of the query is in a text's terms: whole, or as the beginning of one (a word, a name).
int count_of(const Words& text, std::string_view word, Kind kind) {
    int count = 0;
    for (const std::string& one : kind == Kind::joined ? text.joined : kind == Kind::dotted ? text.dotted : text.latin)
        count += kind == Kind::joined ? one == word : one.starts_with(word);
    return count;
}

// How many lines of a text begin with the term and say what it is (`site.search — …`, `term: …`): the term defined
// there, as a table's row or a list of definitions has it.
int defined_in(std::string_view text, std::string_view word) {
    int count = 0;
    for (const auto part : std::views::split(text, '\n')) {
        const std::string_view line(part.begin(), part.end());
        if (line.size() <= word.size() ||
            !std::ranges::equal(line.substr(0, word.size()), word, [](char one, char other) { return std::tolower(static_cast<unsigned char>(one)) == other; }))
            continue;
        const std::string_view rest = line.substr(word.size());
        count += rest.starts_with(" \u2014 ") || rest.starts_with(" - ") || rest.starts_with(": ");
    }
    return count;
}

}  // namespace

std::vector<Hit> search(std::span<const Section> sections, std::string_view query, std::size_t limit) {
    const Words asked = words_of(query);
    // One character outside ASCII alone is a word too ("树").
    std::vector<std::string> single;
    if (asked.joined.empty() && asked.latin.empty()) {
        for (std::size_t at = 0; at < query.size();) {
            const auto byte = static_cast<unsigned char>(query[at]);
            const std::size_t length = std::min<std::size_t>(byte >= 0xF0 ? 4 : byte >= 0xE0 ? 3 : byte >= 0x80 ? 2 : 1, query.size() - at);
            if (byte >= 0x80) single.emplace_back(query.substr(at, length));
            at += length;
        }
    }
    std::vector<Hit> hits;
    if (asked.latin.empty() && asked.joined.empty() && single.empty()) return hits;
    // Each section's words, read once: its title, the headings above it, its text.
    struct Read {
        Words title, over, body;
    };
    std::vector<Read> read;
    read.reserve(sections.size());
    for (const Section& section : sections) {
        std::string trail;
        for (const std::string& above : section.trail) trail += above + "\n";
        read.push_back({words_of(section.title), words_of(trail), words_of(section.text)});
    }
    // A word few sections hold says more of what is asked than one many hold (the tool kernel's `find` weighs its
    // words so): each word asked for counts as many times as the sections outnumber those that hold it.
    const auto rarity = [&](std::string_view word, Kind kind) {
        std::size_t holders = 0;
        for (const Read& each : read)
            if (count_of(each.title, word, kind) + count_of(each.over, word, kind) + count_of(each.body, word, kind) > 0) ++holders;
        return holders == 0 ? 0.0 : static_cast<double>(read.size()) / static_cast<double>(holders);
    };
    // A name asked for with its dots (site.search) is one term: its parts are not asked for alone.
    std::vector<std::string> latin;
    for (const std::string& word : asked.latin)
        if (std::ranges::none_of(asked.dotted, [&](const std::string& name) {
                return std::ranges::any_of(std::views::split(std::string_view(name), '.'), [&](const auto part) { return std::string_view(part) == word; });
            }))
            latin.push_back(word);
    std::vector<double> latin_weight, joined_weight, dotted_weight;
    for (const std::string& word : latin) latin_weight.push_back(rarity(word, Kind::latin));
    for (const std::string& word : asked.joined) joined_weight.push_back(rarity(word, Kind::joined));
    for (const std::string& name : asked.dotted) dotted_weight.push_back(rarity(name, Kind::dotted));
    for (std::size_t index = 0; index < sections.size(); ++index) {
        const Section& section = sections[index];
        const auto& [title, over, body] = read[index];
        double score = 0;
        bool all = true;
        // A term defined on a line of the section weighs as its title does: there it says what the term is.
        const auto weigh = [&](std::string_view word, Kind kind, double weight) {
            const int in_title = count_of(title, word, kind), in_trail = count_of(over, word, kind), in_body = count_of(body, word, kind);
            if (in_title + in_trail + in_body == 0) all = false;
            score += weight * (3.0 * (in_title + defined_in(section.text, word)) + 1.5 * in_trail + std::min(in_body, 5));
        };
        for (std::size_t at = 0; at < latin.size(); ++at) weigh(latin[at], Kind::latin, latin_weight[at]);
        for (std::size_t at = 0; at < asked.joined.size(); ++at) weigh(asked.joined[at], Kind::joined, joined_weight[at]);
        for (std::size_t at = 0; at < asked.dotted.size(); ++at) weigh(asked.dotted[at], Kind::dotted, dotted_weight[at]);
        for (const std::string& character : single)
            if (section.title.contains(character)) score += 3;
            else if (section.text.contains(character)) score += 1;
            else all = false;
        if (!all || score <= 0) continue;
        // The line that says so: the first of its text holding a word asked for, else its beginning.
        std::string excerpt;
        for (const auto line : std::views::split(std::string_view(section.text), '\n')) {
            const std::string_view one(line.begin(), line.end());
            const Words in_line = words_of(one);
            const bool holds = std::ranges::any_of(latin, [&](const std::string& word) { return count_of(in_line, word, Kind::latin) > 0; }) ||
                               std::ranges::any_of(asked.joined, [&](const std::string& word) { return count_of(in_line, word, Kind::joined) > 0; }) ||
                               std::ranges::any_of(asked.dotted, [&](const std::string& name) { return count_of(in_line, name, Kind::dotted) > 0; }) ||
                               std::ranges::any_of(single, [&](const std::string& character) { return one.contains(character); });
            if (excerpt.empty() || holds) excerpt = std::string(one);
            if (holds) break;
        }
        if (excerpt.size() > 240) {
            std::size_t cut = 240;
            while (cut > 0 && (static_cast<unsigned char>(excerpt[cut]) & 0xC0) == 0x80) --cut;  // at a character's start
            excerpt = excerpt.substr(0, cut) + "…";
        }
        hits.push_back({section, score, std::move(excerpt)});
    }
    std::ranges::stable_sort(hits, [](const Hit& a, const Hit& b) { return a.score > b.score; });
    if (hits.size() > limit) hits.resize(limit);
    return hits;
}

std::expected<std::vector<Section>, std::string> sections_from(std::string_view index) {
    const auto parsed = mlibs::json::Document::parse(index, "the site's index");
    if (!parsed) return std::unexpected(parsed.error().text());
    if (parsed->root()["$format"].text().value_or({}) != "search@1") return std::unexpected(std::string("the site's index is no search@1"));
    std::vector<Section> sections;
    for (const mlibs::json::Node& one : parsed->root()["sections"].items()) {
        Section section{one["route"].text().value_or({}), one["anchor"].text().value_or({}), one["title"].text().value_or({}), {}, one["text"].text().value_or({})};
        for (const mlibs::json::Node& above : one["trail"].items()) section.trail.push_back(above.text().value_or({}));
        sections.push_back(std::move(section));
    }
    return sections;
}

}  // namespace oweb::shell
