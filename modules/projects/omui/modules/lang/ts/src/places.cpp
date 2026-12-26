// A source by its places (omui.lang.ts:places). The text is lexed once (mlibs.ts:source) and read as
// a tree: each pair of brackets holds items (the statements of a block, the members of an object, the
// items of a list, the arguments of a call), and an item holds the brackets written in it. An item is
// named among its neighbours by its own name where it has one (a definition, a member's key, an id),
// else by what it is (the call's name), in order.
module omui.lang.ts;

import std;
import mlibs.ts;

namespace omui::lang::ts {

namespace {

namespace source = mlibs::ts::source;
using Code = source::Code;
using Kind = Code::Kind;

struct Group;

struct Unit {
    std::string key;   // among its neighbours
    std::string kind;  // what it is, for those with no name of their own
    bool named = false;  // `key` is its own: matched by it wherever it stands
    std::string id;      // the id written in it (a call's object, an object), "" none
    SourcePlace place;
    std::size_t begin = 0, end = 0;  // its bytes, what is written before it since the item before
    std::size_t at = 0;              // where its code begins
    std::string text;                // lines without indentation and empty ones
    std::string shape;               // the same, each pair of brackets' inside left out
    std::vector<Group> groups;
};

struct Group {
    std::size_t open = 0, close = 0;  // its inside: [open, close)
    char bracket = ' ';
    bool statements = false;  // a block's (or the module's): no commas between items
    std::vector<Unit> items;
};

struct Tree {
    std::string_view text;
    Group root;
};

// The literals written over several lines, in order. What stands on a line that begins in one is what the literal says:
// no indentation.
using Literals = std::vector<std::pair<std::size_t, std::size_t>>;

Literals literals_of(const Code& code) {
    Literals out;
    for (std::size_t token = 0; token < code.size(); ++token)
        if (code.token(token).kind == Kind::literal && code.word(token).contains('\n'))
            out.emplace_back(code.token(token).begin, code.token(token).end);
    return out;
}

bool in_literal(const Literals& literals, std::size_t at) {
    const auto past = std::ranges::upper_bound(literals, at, {}, [](const auto& each) { return each.first; });
    return past != literals.begin() && std::prev(past)->first < at && at < std::prev(past)->second;
}

// Lines without their indentation, the empty ones left out; those of a literal as they are (`from`: where in the text
// the literals were read of this one begins). (Every item's text is made this way: no more than appends.)
std::string plain(std::string_view text, const Literals& literals = {}, std::size_t from = 0) {
    constexpr auto blank = [](char letter) { return letter == ' ' || letter == '\t' || letter == '\r'; };
    std::string out;
    out.reserve(text.size());
    const char* const data = text.data();
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = text.find('\n', at);
        if (end == std::string_view::npos)
            end = text.size();
        const bool begins_in = !literals.empty() && in_literal(literals, from + at);
        const bool ends_in = !literals.empty() && in_literal(literals, from + end);
        std::size_t first = at, last = end;
        while (!begins_in && first < last && blank(data[first])) ++first;
        while (!ends_in && last > first && blank(data[last - 1])) --last;
        if (last > first || begins_in) {
            if (!out.empty())
                out += '\n';
            out.append(data + first, last - first);
        }
        at = end + 1;
    }
    return out;
}

// What stands between two items, or after the last: the comma, what is said of the item before it at the end of its
// line, and the rest, which leads to the next (with what is said of that one on lines of its own).
struct Gap {
    bool        comma = false;
    std::string said, rest;
};
bool comments(std::string_view text) { return text.contains("//") || text.contains("/*"); }
Gap gap(std::string_view text) {
    std::string line;  // up to the end of the item's line, without its comma
    Gap out;
    std::size_t at = 0;
    while (at < text.size() && text[at] != '\n') {
        const bool block = text.substr(at).starts_with("/*"), whole = text.substr(at).starts_with("//");
        if (block || whole) {
            const std::size_t found = block ? text.find("*/", at + 2) : text.find('\n', at);
            const std::size_t end = found == std::string_view::npos ? text.size() : found + (block ? 2 : 0);
            line += text.substr(at, end - at);
            at = end;
            continue;
        }
        if (text[at] == ',' && !out.comma)
            out.comma = true;
        else
            line += text[at];
        ++at;
    }
    const std::string_view rest = text.substr(at);
    // On one line with the next, a comment is as likely that one's.
    if (comments(line) && !rest.empty())
        out.said = line.substr(0, line.find_last_not_of(" \t") + 1), out.rest = rest;
    else
        out.rest = line + std::string(rest);
    return out;
}

bool opens(const Code& code, std::size_t token) {
    return code.is(token, "(") || code.is(token, "[") || code.is(token, "{");
}

std::string unquoted(std::string_view word) {
    if (word.size() >= 2 && (word.front() == '"' || word.front() == '\'' || word.front() == '`') &&
        word.back() == word.front())
        word = word.substr(1, word.size() - 2);
    return std::string(word);
}

bool begins_statement(std::string_view word) {
    constexpr std::array<std::string_view, 14> words{
        "const", "let",   "var", "function", "export", "import", "class",
        "if",    "for",   "while", "return", "switch", "try",    "do"};
    return std::ranges::contains(words, word);
}

bool goes_on(std::string_view word) {
    constexpr std::array<std::string_view, 8> words{"else", "in",        "of",      "instanceof",
                                                    "as",   "satisfies", "extends", "from"};
    return std::ranges::contains(words, word);
}

// The statements between `first` and `last` (both in): each ends at its `;`, or where a line ends
// and the next one can only begin another.
std::vector<std::pair<std::size_t, std::size_t>> statements(const Code& code, std::size_t first,
                                                            std::size_t end) {
    std::vector<std::pair<std::size_t, std::size_t>> out;
    std::size_t start = first;
    for (std::size_t token = first; token < end; ++token) {
        if (opens(code, token))
            token = code.partner(token);
        bool ends = code.is(token, ";");
        if (!ends && token + 1 < end &&
            code.text()
                .substr(code.token(token).end, code.token(token + 1).begin - code.token(token).end)
                .contains('\n')) {
            const std::string_view next = code.word(token + 1), here = code.word(token);
            const bool closed = here == "}" || here == ")" || here == "]" ||
                                code.token(token).kind != Kind::punct;
            const bool waits = here == "return" || here == "new" || here == "await" ||
                               here == "typeof" || here == "export" || here == "default" ||
                               goes_on(here);
            ends = !waits && closed && code.token(token + 1).kind == Kind::name && !goes_on(next);
        }
        if (ends) {
            out.emplace_back(start, token);
            start = token + 1;
        }
    }
    if (start < end)
        out.emplace_back(start, end - 1);
    return out;
}

// Whether the `{` at `open` begins a block of statements rather than an object.
bool block(const Code& code, std::size_t open) {
    if (!code.is(open, "{") || open == 0)
        return false;
    const std::string_view before = code.word(open - 1);
    if (before == ")" || before == "=>" || before == "else" || before == "try" || before == "do" ||
        before == "finally")
        return true;
    if (before == ">" && open >= 2 && code.is(open - 2, "="))
        return true;
    return open >= 2 && code.token(open - 1).kind == Kind::name &&
           (code.is(open - 2, "class") || code.is(open - 2, "extends"));
}

struct Reader {
    const Code& code;
    const Literals literals = literals_of(code);

    // What is written from `begin` to `end`, without its indentation.
    std::string written(std::size_t begin, std::size_t end) const { return plain(code.text().substr(begin, end - begin), literals, begin); }

    // The id a call's object or an object literal gives, "" none.
    std::string id_of(std::size_t first, std::size_t last) const {
        std::size_t object = first;
        while (object <= last && !opens(code, object)) ++object;
        if (object > last)
            return {};
        if (code.is(object, "(")) {
            if (!code.is(object + 1, "{"))
                return {};
            ++object;
        } else if (!code.is(object, "{") || object != first) {
            return {};
        }
        const auto member = code.member(object, "id");
        if (!member || member->second < member->first + 2)
            return {};
        const std::size_t value = member->first + 2;
        if (value != member->second || code.token(value).kind != Kind::literal)
            return {};
        return unquoted(code.word(value));
    }

    void name(Unit& unit, const Group& group, std::size_t first, std::size_t last,
              std::size_t index) const {
        const auto word = [&](std::size_t offset) -> std::string_view {
            return first + offset <= last ? code.word(first + offset) : std::string_view();
        };
        const auto named = [&](std::string key) {
            unit.key = std::move(key);
            unit.named = true;
        };
        unit.id = id_of(first, last);
        if (group.statements) {
            std::size_t skip = 0;
            if (word(skip) == "export")
                ++skip;
            if (word(skip) == "default")
                return named("default");
            if (word(skip) == "async")
                ++skip;
            const std::string_view lead = word(skip);
            if ((lead == "const" || lead == "let" || lead == "var" || lead == "function" ||
                 lead == "class") &&
                first + skip + 1 <= last && code.token(first + skip + 1).kind == Kind::name)
                return named(std::string(word(skip + 1)));
            if (lead == "import")
                return named(std::format("import {}", unquoted(code.word(
                                                          code.is(last, ";") ? last - 1 : last))));
            if (lead == "return")
                return named("return");
        }
        if (group.bracket == '(' && !group.statements)
            return named(std::format("@{}", index));
        if (group.bracket == '{' && !group.statements) {
            std::size_t at = 0;
            if (word(0) == "async" || word(0) == "get" || word(0) == "set")
                at = first + 1 <= last && !code.is(first + 1, ":") && !code.is(first + 1, "(") &&
                             !code.is(first + 1, ",")
                         ? 1
                         : 0;
            if (word(at).starts_with('.'))  // a spread
                return named(written(code.token(first).begin, code.token(last).end));
            return named(unquoted(word(at)));
        }
        if (!unit.id.empty())
            return named(std::format("#{}", unit.id));
        if (first == last && code.token(first).kind == Kind::literal)
            return named(std::string(word(0)));
        // What it is: a call's name, a name, a bracket.
        std::size_t head = 0;
        while (word(head + 1) == "." && first + head + 2 <= last) head += 2;
        unit.kind = std::string(word(head));
        if (first == last && code.token(first).kind == Kind::name)
            return named(unit.kind);
        unit.key = unit.kind;
    }

    Group group(std::size_t open, std::size_t close, bool statement_list,
                const SourcePlace& outer) const {
        Group out;
        out.open = code.token(open).end;
        out.close = code.token(close).begin;
        out.bracket = code.word(open).front();
        out.statements = statement_list;
        const auto ranges = statement_list ? statements(code, open + 1, close) : code.items(open);
        items(out, ranges, outer);
        return out;
    }

    void items(Group& out, std::span<const std::pair<std::size_t, std::size_t>> ranges,
               const SourcePlace& outer) const {
        const std::string_view text = code.text();
        std::size_t from = out.open;
        for (std::size_t index = 0; index < ranges.size(); ++index) {
            const auto [first, last] = ranges[index];
            Unit unit;
            // What is written before it, after the comma of the one before and that one's comment.
            if (index > 0) {
                const std::size_t after = ranges[index - 1].second + 1;
                if (!out.statements && code.is(after, ","))
                    from = code.token(after).end;
                const auto line = text.find('\n', from);
                if (line != std::string_view::npos && line < code.token(first).begin &&
                    text.substr(from, line - from).contains("//"))
                    from = line + 1;
            }
            unit.at = code.token(first).begin;
            unit.begin = std::min(text.find_first_not_of(" \t\r\n", from), unit.at);
            unit.end = code.token(last).end;
            name(unit, out, first, last, index);
            out.items.push_back(std::move(unit));
            from = code.token(last).end;
        }
        // Neighbours of one name or kind are told apart by their order among themselves.
        std::map<std::string, std::size_t, std::less<>> seen;
        std::map<std::string, std::size_t, std::less<>> all;
        for (const Unit& unit : out.items) ++all[unit.key];
        for (std::size_t index = 0; index < out.items.size(); ++index) {
            Unit& unit = out.items[index];
            if (all[unit.key] > 1) {
                unit.kind = unit.key;
                unit.named = false;
                if (const std::size_t before = seen[unit.key]++; before > 0)
                    unit.key = std::format("{}~{}", unit.key, before);
            }
            fill(unit, out, ranges[index].first, ranges[index].second, outer);
        }
    }

    void fill(Unit& unit, const Group& in, std::size_t first, std::size_t last,
              const SourcePlace& outer) const {
        unit.place = outer;
        unit.place.key = outer.key;
        if (!outer.key.empty())
            unit.place.key += '/';
        unit.place.key += unit.key;
        const bool member = in.bracket == '{' && !in.statements;
        if (outer.definition.empty() && in.bracket == ' ')
            unit.place.definition = unit.key;
        if (!unit.id.empty()) {
            unit.place.component = unit.id;
            unit.place.inner.clear();
            unit.place.property.clear();
        } else if (member) {
            // (the object a call is given is no property of its own)
            unit.place.property = outer.property.empty()
                                      ? unit.key
                                      : std::format("{}.{}", outer.property, unit.key);
        } else if (in.bracket == '[' && !unit.kind.empty()) {
            unit.place.inner = outer.inner.empty()
                                   ? unit.key
                                   : std::format("{} > {}", outer.inner, unit.key);
            unit.place.property.clear();
        }
        unit.text = written(unit.begin, unit.end);
        std::string shape;
        std::size_t from = unit.begin;
        for (std::size_t token = first; token <= last; ++token) {
            if (!opens(code, token))
                continue;
            const std::size_t close = code.partner(token);
            const bool list = block(code, token);
            Group inner = group(token, close, list, unit.place);
            shape += written(from, inner.open);
            // What is written after the last item belongs to the shape, but what is said of that item on its line: it is
            // the item's.
            std::size_t tail = close > token + 1 ? code.token(close - 1).end : inner.open;
            if (close > token + 1)
                tail = inner.close - gap(code.text().substr(tail, inner.close - tail)).rest.size();
            std::string rest = written(tail, inner.close);
            std::erase(rest, ',');
            shape += std::format("\n{}\n", rest);
            from = inner.close;
            unit.groups.push_back(std::move(inner));
            token = close;
        }
        shape += written(from, unit.end);
        unit.shape = std::move(shape);
    }
};

std::optional<Tree> read(std::string_view text) {
    const auto code = Code::of(text);
    if (!code)
        return std::nullopt;
    Tree tree;
    tree.text = text;
    tree.root.open = 0;
    tree.root.close = text.size();
    tree.root.statements = true;
    Reader reader{*code};
    reader.items(tree.root, statements(*code, 0, code->size()), {});
    return tree;
}

// A text and its tree, which views it.
struct Read {
    std::string text;
    std::optional<Tree> tree;
};

// `text` read, or the reading kept of it: one write compares and merges the same few texts (what the
// writer had, what runs, what comes of it), and reading is most of what that costs. What is kept
// follows from the text alone.
std::shared_ptr<const Read> read_kept(std::string_view text) {
    static thread_local std::array<std::shared_ptr<const Read>, 8> kept;
    static thread_local std::size_t next = 0;
    for (const auto& one : kept)
        if (one && one->text == text)
            return one;
    auto made = std::make_shared<Read>();
    made->text = text;
    made->tree = read(made->text);
    kept[next++ % kept.size()] = made;
    return made;
}

// Which item of `other` each item of `base` is, if any: by its own name, then by the same text, then
// by its kind in order.
std::vector<std::optional<std::size_t>> match(const Group& base, const Group& other) {
    std::vector<std::optional<std::size_t>> out(base.items.size());
    std::vector<bool> taken(other.items.size());
    const auto pair_by = [&](const auto& same) {
        for (std::size_t index = 0; index < base.items.size(); ++index) {
            if (out[index])
                continue;
            for (std::size_t at = 0; at < other.items.size(); ++at)
                if (!taken[at] && same(base.items[index], other.items[at])) {
                    out[index] = at;
                    taken[at] = true;
                    break;
                }
        }
    };
    pair_by([](const Unit& one, const Unit& two) {
        return one.named && two.named && one.key == two.key;
    });
    pair_by([](const Unit& one, const Unit& two) { return one.text == two.text; });
    pair_by([](const Unit& one, const Unit& two) {
        return !one.kind.empty() && one.kind == two.kind;
    });
    return out;
}

// The items of `after` that are not where they were: not of the longest run that kept their order.
std::vector<bool> moved_of(std::span<const std::size_t> order) {
    std::vector<std::size_t> length(order.size(), 1), back(order.size(), order.size());
    std::size_t best = order.size();
    for (std::size_t index = 0; index < order.size(); ++index) {
        for (std::size_t before = 0; before < index; ++before)
            if (order[before] < order[index] && length[before] + 1 > length[index]) {
                length[index] = length[before] + 1;
                back[index] = before;
            }
        if (best == order.size() || length[index] > length[best])
            best = index;
    }
    std::vector<bool> moved(order.size(), true);
    for (std::size_t at = best; at < order.size(); at = back[at]) moved[at] = false;
    return moved;
}

// Every item with an id of its own, by that id, wherever it stands.
void with_ids(const Group& group, std::map<std::string, const Unit*, std::less<>>& out) {
    for (const Unit& unit : group.items) {
        if (unit.key.starts_with('#'))
            out.emplace(unit.key, &unit);
        for (const Group& inner : unit.groups) with_ids(inner, out);
    }
}

// ── what changed ──

struct Differ {
    std::vector<PlaceChange> out;

    static PlaceChange change(PlaceEdit edit, const Unit* before, const Unit* after, Bytes was,
                              Bytes is) {
        PlaceChange one;
        one.edit = edit;
        one.place = after ? after->place : before->place;
        one.before = before ? before->text : std::string();
        one.after = after ? after->text : std::string();
        one.was = was;
        one.is = is;
        return one;
    }

    void unit(const Unit& before, const Unit& after) {
        if (before.text == after.text)
            return;
        if (before.shape != after.shape || before.groups.size() != after.groups.size() ||
            before.groups.empty()) {
            out.push_back(change(PlaceEdit::changed, &before, &after, {before.begin, before.end},
                                 {after.begin, after.end}));
            return;
        }
        for (std::size_t index = 0; index < before.groups.size(); ++index)
            group(before.groups[index], after.groups[index]);
    }

    void group(const Group& before, const Group& after) {
        const auto found = match(before, after);
        std::vector<bool> there(after.items.size());
        std::vector<std::size_t> order, of;  // matched pairs, in `before`'s order
        for (std::size_t index = 0; index < before.items.size(); ++index) {
            if (!found[index])
                continue;
            there[*found[index]] = true;
            order.push_back(*found[index]);
            of.push_back(index);
        }
        const auto moved = moved_of(order);
        for (std::size_t pair = 0; pair < order.size(); ++pair) {
            const Unit &one = before.items[of[pair]], &two = after.items[order[pair]];
            if (moved[pair])
                out.push_back(change(PlaceEdit::moved, &one, &two, {one.begin, one.end},
                                     {two.begin, two.end}));
            unit(one, two);
        }
        for (std::size_t index = 0; index < before.items.size(); ++index) {
            if (found[index])
                continue;
            const Unit& one = before.items[index];
            out.push_back(change(PlaceEdit::removed, &one, nullptr, {one.begin, one.end},
                                 {after.open, after.open}));
        }
        for (std::size_t index = 0; index < after.items.size(); ++index) {
            if (there[index])
                continue;
            const Unit& two = after.items[index];
            out.push_back(change(PlaceEdit::added, nullptr, &two, {before.close, before.close},
                                 {two.begin, two.end}));
        }
    }

    // What was taken from one list and put into another, by its id: one move.
    void join_moves(const std::map<std::string, const Unit*, std::less<>>& before,
                    const std::map<std::string, const Unit*, std::less<>>& after) {
        std::vector<std::pair<const Unit*, const Unit*>> moves;
        std::erase_if(out, [&](const PlaceChange& one) {
            if (one.edit != PlaceEdit::removed && one.edit != PlaceEdit::added)
                return false;
            const auto slash = one.place.key.rfind('/');
            const std::string key = one.place.key.substr(slash + 1);
            if (!key.starts_with('#'))
                return false;
            const auto was = before.find(key), is = after.find(key);
            if (was == before.end() || is == after.end())
                return false;
            if (one.edit == PlaceEdit::added)
                moves.emplace_back(was->second, is->second);
            return true;
        });
        for (const auto& [was, is] : moves) {
            out.push_back(change(PlaceEdit::moved, was, is, {was->begin, was->end},
                                 {is->begin, is->end}));
            unit(*was, *is);
        }
    }
};

// Whether two keys name one place: the order among neighbours of one kind aside, which a neighbour
// put in before them changes.
bool same_place(std::string_view one, std::string_view two) {
    const auto bare = [](std::string_view key) {
        std::string out;
        bool order = false;
        for (const char letter : key) {
            if (letter == '~' || letter == '/')
                order = letter == '~';
            if (!order)
                out += letter;
        }
        return out;
    };
    return bare(one) == bare(two);
}

// ── three merged ──

struct Merger {
    const Tree &base, &mine, &running;
    bool over = false;
    std::map<std::string, const Unit*, std::less<>> in_base, in_mine, in_running;  // by id
    std::set<std::string, std::less<>> moved;  // ids one of the two put elsewhere
    std::vector<PlaceConflict> conflicts;

    // Whether `place` holds something that was put from one list into another: what changed in it
    // is then merged item by item, never taken whole from one side.
    bool holds_moved(const Unit& held) const {
        if (moved.contains(held.key))
            return true;
        return std::ranges::any_of(held.groups, [&](const Group& group) {
            return std::ranges::any_of(group.items,
                                       [&](const Unit& unit) { return holds_moved(unit); });
        });
    }

    void conflict(const Unit& place, const Unit* was, const Unit* my, const Unit* their) {
        std::size_t line = 0;
        if (their)
            line = 1 + static_cast<std::size_t>(
                           std::ranges::count(running.text.substr(0, their->at), '\n'));
        conflicts.push_back({place.place, was ? was->text : std::string(),
                             my ? my->text : std::string(), their ? their->text : std::string(),
                             line});
    }

    static std::string indent_at(std::string_view text, std::size_t at) {
        const auto line = text.rfind('\n', at == 0 ? 0 : at - 1);
        const std::size_t start = line == std::string_view::npos || at == 0 ? 0 : line + 1;
        const std::size_t first = text.find_first_not_of(" \t", start);
        return std::string(text.substr(start, std::min(first, text.size()) - start));
    }

    // The later lines of `text`, indented by `from` where it stood, for a place indented by `to`: a literal's lines are
    // what it says, and stay.
    static std::string indented(std::string text, std::string_view from, std::string_view to) {
        if (from == to || !text.contains('\n'))
            return text;
        Literals literals;
        if (text.contains('`')) {
            const auto code = Code::of_script(text);
            if (!code)
                return text;
            literals = literals_of(*code);
        }
        std::string out;
        out.reserve(text.size());
        for (std::size_t at = 0; at < text.size();) {
            const std::size_t end = std::min(text.find('\n', at), text.size() - 1) + 1;
            std::string_view line = std::string_view(text).substr(at, end - at);
            if (at > 0 && line != "\n" && line != "\r\n" && line.starts_with(from) && !in_literal(literals, at)) {
                out += to;
                line.remove_prefix(from.size());
            }
            out += line;
            at = end;
        }
        return out;
    }

    // `unit`'s bytes of `tree`, its later lines indented for a place indented by `indent`.
    static std::string raw(const Tree& tree, const Unit& unit, std::optional<std::string> indent) {
        std::string out(tree.text.substr(unit.begin, unit.end - unit.begin));
        return indent ? indented(std::move(out), indent_at(tree.text, unit.begin), *indent) : out;
    }

    // What one of the two put in (mine, or theirs), whole — and in it what it took from elsewhere, by
    // its id, as the other has changed it: an element wrapped in a new one by one of them and given
    // other words by the other comes out wrapped, with those words.
    std::string taken(bool mines, const Unit& made, std::optional<std::string> indent) {
        const Tree& from = mines ? mine : running;
        const auto& elsewhere = mines ? in_running : in_mine;
        struct Span {
            std::size_t begin, end;
            std::string text;
        };
        std::vector<Span> spans;
        const auto look = [&](this const auto& look, const Unit& holder) -> void {
            for (const Group& inner : holder.groups)
                for (const Unit& held : inner.items) {
                    const auto origin = held.key.starts_with('#') ? in_base.find(held.key) : in_base.end();
                    if (origin == in_base.end()) {
                        look(held);
                        continue;
                    }
                    const Unit& was = *origin->second;
                    const auto found = elsewhere.find(held.key);
                    if (found == elsewhere.end()) {  // the other took it out
                        conflict(held, &was, mines ? &held : nullptr, mines ? nullptr : &held);
                        continue;
                    }
                    const Unit& other = *found->second;
                    if (!same_place(other.place.key, was.place.key) && !same_place(other.place.key, held.place.key)) {
                        conflict(held, &was, mines ? &held : &other, mines ? &other : &held);  // both put it elsewhere
                        continue;
                    }
                    if (other.text == was.text)
                        continue;
                    std::string text = mines ? unit(was, held, other) : unit(was, other, held);
                    if (mines)  // (laid out as it stands in the running text)
                        text = indented(std::move(text), indent_at(running.text, other.begin), indent_at(mine.text, held.begin));
                    spans.push_back({held.begin, held.end, std::move(text)});
                }
        };
        look(made);
        if (spans.empty())
            return raw(from, made, std::move(indent));
        std::string out;
        std::size_t at = made.begin;
        for (const Span& span : spans) {
            out += from.text.substr(at, span.begin - at);
            out += span.text;
            at = span.end;
        }
        out += from.text.substr(at, made.end - at);
        return indent ? indented(std::move(out), indent_at(from.text, made.begin), *indent) : out;
    }

    // One place as it comes out: the running text's, with what mine changed in it.
    std::string unit(const Unit& was, const Unit& my, const Unit& their) {
        const auto theirs_as_is = [&] { return raw(running, their, std::nullopt); };
        const std::string indent = indent_at(running.text, their.begin);
        if (my.text == their.text)
            return theirs_as_is();
        if (moved.empty() || !(holds_moved(was) || holds_moved(my) || holds_moved(their))) {
            if (my.text == was.text)
                return theirs_as_is();
            if (their.text == was.text)
                return raw(mine, my, indent);
        }
        if (was.shape == my.shape && was.shape == their.shape && !was.groups.empty() &&
            was.groups.size() == my.groups.size() && was.groups.size() == their.groups.size()) {
            std::string out;
            std::size_t from = their.begin;
            for (std::size_t index = 0; index < their.groups.size(); ++index) {
                out += running.text.substr(from, their.groups[index].open - from);
                out += group(was.groups[index], my.groups[index], their.groups[index]);
                from = their.groups[index].close;
            }
            out += running.text.substr(from, their.end - from);
            return out;
        }
        if (my.text == was.text)
            return theirs_as_is();
        if (their.text == was.text)
            return raw(mine, my, indent);
        conflict(their, &was, &my, &their);
        return over ? raw(mine, my, indent) : theirs_as_is();
    }

    struct Entry {
        std::string text;
        std::optional<std::size_t> of_running, of_mine;  // its items there
        std::optional<std::string> said = std::nullopt;  // of it at the end of its line, where that is mine's
    };

    std::string group(const Group& was, const Group& my, const Group& their) {
        const auto in_my = match(was, my), in_their = match(was, their), same = match(my, their);
        std::vector<std::optional<std::size_t>> their_of(their.items.size()),
            my_of(my.items.size());  // the base item each is
        for (std::size_t index = 0; index < was.items.size(); ++index) {
            if (in_my[index])
                my_of[*in_my[index]] = index;
            if (in_their[index])
                their_of[*in_their[index]] = index;
        }

        std::vector<Entry> entries;
        for (std::size_t at = 0; at < their.items.size(); ++at) {
            const Unit& their_unit = their.items[at];
            const auto origin = their_of[at];
            Entry entry{raw(running, their_unit, std::nullopt), at, std::nullopt};
            if (!origin) {  // theirs added it, here or from elsewhere
                if (!in_base.contains(their_unit.key))
                    entry.text = taken(false, their_unit, std::nullopt);
                for (std::size_t index = 0; index < my.items.size(); ++index)
                    if (same[index] == at && !my_of[index] &&
                        my.items[index].text == their_unit.text)
                        entry.of_mine = index;
                if (their_unit.key.starts_with('#')) {
                    const auto from_base = in_base.find(their_unit.key);
                    const auto my_now = in_mine.find(their_unit.key);
                    if (from_base != in_base.end() && my_now != in_mine.end()) {
                        entry.text = unit(*from_base->second, *my_now->second, their_unit);
                    } else if (from_base != in_base.end()) {  // mine took out what theirs moved
                        conflict(their_unit, from_base->second, nullptr, &their_unit);
                        if (over)
                            continue;
                    }
                }
                entries.push_back(std::move(entry));
                continue;
            }
            const Unit& origin_unit = was.items[*origin];
            if (const auto mine_at = in_my[*origin]) {
                entry.of_mine = *mine_at;
                entry.text = unit(origin_unit, my.items[*mine_at], their_unit);
            } else if (origin_unit.key.starts_with('#') && in_mine.contains(origin_unit.key)) {
                continue;  // mine moved it elsewhere: it is merged there
            } else if (their_unit.text != origin_unit.text) {
                conflict(their_unit, &origin_unit, nullptr, &their_unit);  // mine took out what
                if (over)                                                  // theirs changed
                    continue;
            } else {
                continue;  // mine took it out
            }
            entries.push_back(std::move(entry));
        }

        // What theirs took out and mine changed.
        for (std::size_t index = 0; index < was.items.size(); ++index) {
            const Unit& origin_unit = was.items[index];
            if (in_their[index] || !in_my[index] ||
                (origin_unit.key.starts_with('#') && in_running.contains(origin_unit.key)))
                continue;
            const Unit& my_unit = my.items[*in_my[index]];
            if (my_unit.text == origin_unit.text)
                continue;
            conflict(origin_unit, &origin_unit, &my_unit, nullptr);
            if (over)
                insert(entries, my, *in_my[index], their, raw_for(my_unit, their));
        }

        // What mine added, or moved here.
        for (std::size_t index = 0; index < my.items.size(); ++index) {
            const Unit& my_unit = my.items[index];
            if (my_of[index])
                continue;
            if (std::ranges::any_of(entries, [&](const Entry& entry) {
                    return entry.of_mine == index;
                }))
                continue;
            if (my_unit.key.starts_with('#') && in_base.contains(my_unit.key)) {
                const Unit& origin = *in_base.find(my_unit.key)->second;
                const auto there = in_running.find(my_unit.key);
                if (there == in_running.end()) {
                    conflict(my_unit, &origin, &my_unit, nullptr);
                    if (over)
                        insert(entries, my, index, their, raw_for(my_unit, their));
                    continue;
                }
                // Theirs may have moved it too: it stays where theirs put it.
                if (!same_place(there->second->place.key, origin.place.key))
                    continue;
                insert(entries, my, index, their, unit(origin, my_unit, *there->second));
                continue;
            }
            if (my_unit.named) {
                const auto theirs = std::ranges::find_if(entries, [&](const Entry& entry) {
                    return entry.of_running && !their_of[*entry.of_running] &&
                           their.items[*entry.of_running].named &&
                           their.items[*entry.of_running].key == my_unit.key;
                });
                if (theirs != entries.end()) {  // both put in one of that name
                    const Unit& their_unit = their.items[*theirs->of_running];
                    theirs->of_mine = index;
                    if (their_unit.text == my_unit.text)
                        continue;
                    conflict(their_unit, nullptr, &my_unit, &their_unit);
                    if (over)
                        theirs->text = raw(mine, my_unit, indent_at(running.text, their_unit.begin));
                    continue;
                }
            }
            insert(entries, my, index, their);
        }

        // What is said of an item at the end of its line, where mine says something else than it did.
        for (Entry& entry : entries) {
            if (!entry.of_running || !entry.of_mine || !their_of[*entry.of_running])
                continue;
            const Unit& their_unit = their.items[*entry.of_running];
            const std::size_t origin = *their_of[*entry.of_running];
            const std::string before = gap_after(base, was, origin).said, own = gap_after(mine, my, *entry.of_mine).said,
                              now = gap_after(running, their, *entry.of_running).said;
            if (own == before || own == now)
                continue;
            if (now != before) {
                conflict(their_unit, &was.items[origin], &my.items[*entry.of_mine], &their_unit);
                if (!over)
                    continue;
            }
            entry.said = own;
        }

        order(entries, was, in_my, in_their, their_of);
        return written(entries, my, their);
    }

    // How deep what is put into `their` stands (none: as it stood in mine).
    std::optional<std::string> indent_in(const Group& their) const {
        return their.items.empty() ? std::nullopt : std::optional(indent_at(running.text, their.items.front().begin));
    }
    std::string raw_for(const Unit& my_unit, const Group& their) const { return raw(mine, my_unit, indent_in(their)); }

    static Gap gap_after(const Tree& tree, const Group& in, std::size_t item) {
        const std::size_t begin = in.items[item].end, end = item + 1 < in.items.size() ? in.items[item + 1].begin : in.close;
        return gap(tree.text.substr(begin, end - begin));
    }
    // The space alone, of what may say something too.
    static std::string space(std::string_view text) {
        if (!comments(text))
            return std::string(text);
        const auto line = text.rfind('\n');
        return line == std::string_view::npos ? std::string(" ") : std::string(text.substr(line));
    }

    // Mine's item `index`, after what comes before it in mine.
    void insert(std::vector<Entry>& entries, const Group& my, std::size_t index,
                const Group& their, std::optional<std::string> text = std::nullopt) {
        std::size_t at = 0;
        for (std::size_t before = index; before-- > 0;) {
            const auto found = std::ranges::find_if(
                entries, [&](const Entry& entry) { return entry.of_mine == before; });
            if (found != entries.end()) {
                at = static_cast<std::size_t>(found - entries.begin()) + 1;
                break;
            }
        }
        if (!text)
            text = taken(true, my.items[index], indent_in(their));
        entries.insert(entries.begin() + static_cast<std::ptrdiff_t>(at),
                       Entry{std::move(*text), std::nullopt, index});
    }

    // Mine's new order, where theirs kept the old one.
    static void order(std::vector<Entry>& entries, const Group& was,
                      const std::vector<std::optional<std::size_t>>& in_my,
                      const std::vector<std::optional<std::size_t>>& in_their,
                      const std::vector<std::optional<std::size_t>>& their_of) {
        const auto kept = [&](const std::vector<std::optional<std::size_t>>& in) {
            std::size_t last = 0;
            bool first = true;
            for (std::size_t index = 0; index < was.items.size(); ++index) {
                if (!in[index])
                    continue;
                if (!first && *in[index] < last)
                    return false;
                last = *in[index];
                first = false;
            }
            return true;
        };
        if (kept(in_my) || !kept(in_their))
            return;
        std::vector<std::size_t> places;
        std::vector<Entry> both;
        for (std::size_t at = 0; at < entries.size(); ++at) {
            const Entry& entry = entries[at];
            if (entry.of_mine && entry.of_running && their_of[*entry.of_running]) {
                places.push_back(at);
                both.push_back(entry);
            }
        }
        std::ranges::stable_sort(both, {}, [](const Entry& entry) { return *entry.of_mine; });
        for (std::size_t index = 0; index < places.size(); ++index)
            entries[places[index]] = std::move(both[index]);
    }

    // A group's inside: its items as they come out, laid out as the running one is.
    std::string written(const std::vector<Entry>& entries, const Group& my, const Group& their) {
        const std::string_view text = running.text;
        const bool same_places =
            entries.size() == their.items.size() &&
            std::ranges::all_of(std::views::iota(std::size_t{0}, entries.size()),
                                [&](std::size_t at) { return entries[at].of_running == at && !entries[at].said; });
        if (same_places) {
            std::string out;
            std::size_t from = their.open;
            for (std::size_t at = 0; at < entries.size(); ++at) {
                out += text.substr(from, their.items[at].begin - from);
                out += entries[at].text;
                from = their.items[at].end;
            }
            out += text.substr(from, their.close - from);
            return out;
        }
        if (entries.empty())
            return {};
        // The space before the first, between two, and after the last: the running text's, what is said of an item going
        // where the item goes.
        const Tree& laid_in = their.items.empty() ? mine : running;
        const Group& laid = their.items.empty() ? my : their;
        const std::string_view from = laid_in.text;
        std::string lead, between;
        Gap tail;
        if (!laid.items.empty()) {
            lead = from.substr(laid.open, laid.items.front().begin - laid.open);
            tail = gap_after(laid_in, laid, laid.items.size() - 1);
        }
        if (laid.items.size() > 1)
            between = space(gap_after(laid_in, laid, 0).rest);
        else if (their.statements)
            between = std::format("\n{}", laid.items.empty()
                                              ? std::string()
                                              : indent_at(from, laid.items.front().begin));
        else
            between = lead.contains('\n') ? space(lead) : std::string(" ");
        // What is said of an item at the end of its line, and what leads to it.
        const auto said_of = [&](const Entry& entry) {
            return entry.said        ? *entry.said
                   : entry.of_running ? gap_after(running, their, *entry.of_running).said
                   : entry.of_mine  ? gap_after(mine, my, *entry.of_mine).said
                                    : std::string();
        };
        const auto leads_to = [&](const Entry& entry) {
            if (entry.of_running && *entry.of_running > 0)
                return gap_after(running, their, *entry.of_running - 1).rest;
            if (entry.of_running)  // the first, which stands later now: with what is said over it
                return comments(lead) && lead.starts_with('\n') ? lead : between;
            if (entry.of_mine && *entry.of_mine > 0)
                if (std::string own = gap_after(mine, my, *entry.of_mine - 1).rest; comments(own) && own.starts_with('\n'))
                    return indented(std::move(own), indent_at(mine.text, my.items[*entry.of_mine].begin), indent_in(their).value_or(std::string()));
            return between;
        };
        // A comment to the end of a line has its line end after it.
        const auto after = [&](std::string said, std::string next) {
            const bool open = said.contains("//") && !next.starts_with('\n');
            return said + (open ? (between.starts_with('\n') ? space(between) : std::string("\n")) : std::string()) + next;
        };
        std::string out = (entries.front().of_running == std::size_t{0} || their.items.empty() ? lead : space(lead)) + entries.front().text;
        const bool commas = !their.statements && (laid.items.size() < 2 || gap_after(laid_in, laid, 0).comma);
        for (std::size_t at = 1; at < entries.size(); ++at) {
            if (commas)
                out += ',';
            out += after(said_of(entries[at - 1]), leads_to(entries[at]));
            out += entries[at].text;
        }
        if (tail.comma)
            out += ',';
        out += after(said_of(entries.back()), tail.rest);
        return out;
    }

    std::string whole() {
        // The module's statements, and what is written after the last.
        const auto tail = [](const Tree& tree) {
            const std::size_t at = tree.root.items.empty() ? 0 : tree.root.items.back().end;
            return tree.text.substr(at);
        };
        std::string out = group(base.root, mine.root, running.root);
        if (plain(tail(mine)) != plain(tail(base)) && plain(tail(running)) == plain(tail(base))) {
            const std::string_view theirs = tail(running);
            if (out.ends_with(theirs))
                out.erase(out.size() - theirs.size());
            out += tail(mine);
        }
        return out;
    }
};

}  // namespace

std::string SourcePlace::said() const {
    std::string name = !component.empty() ? component : definition;
    if (name.empty() || name.starts_with('@'))
        return key;
    std::string out = std::format("`{}`", name);
    if (!inner.empty())
        out += std::format(" > {}", inner);
    if (!property.empty())
        out += std::format(".{}", property);
    return out;
}

std::optional<std::vector<PlaceChange>> place_changes(std::string_view before,
                                                      std::string_view after) {
    const auto first = read_kept(before), second = read_kept(after);
    const std::optional<Tree>&was = first->tree, &is = second->tree;
    if (!was || !is)
        return std::nullopt;
    Differ differ;
    differ.group(was->root, is->root);
    std::map<std::string, const Unit*, std::less<>> ids_before, ids_after;
    with_ids(was->root, ids_before);
    with_ids(is->root, ids_after);
    differ.join_moves(ids_before, ids_after);
    return std::move(differ.out);
}

std::optional<std::string> place_text(std::string_view source, std::string_view key) {
    const auto kept = read_kept(source);
    const std::optional<Tree>& tree = kept->tree;
    if (!tree)
        return std::nullopt;
    std::function<const Unit*(const Group&)> find = [&](const Group& in) -> const Unit* {
        for (const Unit& unit : in.items) {
            if (unit.place.key == key)
                return &unit;
            if (!key.starts_with(unit.place.key + "/"))
                continue;
            for (const Group& inner : unit.groups)
                if (const Unit* found = find(inner))
                    return found;
        }
        return nullptr;
    };
    const Unit* unit = find(tree->root);
    return unit ? std::optional(unit->text) : std::nullopt;
}

std::optional<PlaceMerge> merge_places(std::string_view base, std::string_view mine,
                                       std::string_view running, bool over) {
    const auto first = read_kept(base), second = read_kept(mine), third = read_kept(running);
    const std::optional<Tree>&was = first->tree, &my = second->tree, &their = third->tree;
    if (!was || !my || !their)
        return std::nullopt;
    Merger merger{*was, *my, *their, over, {}, {}, {}, {}, {}};
    with_ids(was->root, merger.in_base);
    with_ids(my->root, merger.in_mine);
    with_ids(their->root, merger.in_running);
    for (const auto& [id, unit] : merger.in_base)
        for (const auto* side : {&merger.in_mine, &merger.in_running})
            if (const auto found = side->find(id);
                found != side->end() && !same_place(found->second->place.key, unit->place.key))
                merger.moved.insert(id);
    PlaceMerge out{merger.whole(), std::move(merger.conflicts)};
    if (!read_kept(out.text)->tree)  // (and what compares it next finds it read)
        return std::nullopt;
    return out;
}

}  // namespace omui::lang::ts
