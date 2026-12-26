// mlibs.json: three JSON values merged (json.cppm's `merge`), and edits at pointers applied to a text.
module mlibs.json;

import std;
import nlohmann.json;

namespace mlibs::json {

namespace {

// Two values the same: both absent, or both there and written alike.
bool same(const Node& one, const Node& other) {
    if (!one || !other) return !one && !other;
    return one.dump() == other.dump();
}

std::string child(std::string_view pointer, std::string_view key) { return std::format("{}/{}", pointer, escape(key)); }
std::string child(std::string_view pointer, std::size_t index) { return std::format("{}/{}", pointer, index); }

// An array whose elements are all objects with a distinct member `key`, a string or a number: their keys in order, as
// written (`"a"`, `3`).
std::optional<std::vector<std::string>> keyed(const Node& array, std::string_view key) {
    if (!array || !array.is_array()) return std::nullopt;
    std::vector<std::string> out;
    std::set<std::string> seen;
    for (const Node& item : array.items()) {
        const Node named = item.is_object() ? item[key] : Node{};
        if (!named || (!named.is_string() && !named.is_number())) return std::nullopt;
        std::string name = named.dump();
        if (!seen.insert(name).second) return std::nullopt;
        out.push_back(std::move(name));
    }
    return out;
}

Node element(const Node& array, const std::vector<std::string>& keys, std::string_view name) {
    const auto found = std::ranges::find(keys, name);
    return found == keys.end() ? Node{} : array[static_cast<std::size_t>(found - keys.begin())];
}

// What a side changed of an array, as one run: base's elements `from` to `until` are its elements `from` to `end`.
struct Run {
    std::size_t from = 0, until = 0, end = 0;
};
Run run_of(const Node& base, const Node& side) {
    const std::size_t shared = std::min(base.size(), side.size());
    std::size_t before = 0, after = 0;
    while (before < shared && same(base[before], side[before])) ++before;
    while (after < shared - before && same(base[base.size() - 1 - after], side[side.size() - 1 - after])) ++after;
    return {.from = before, .until = base.size() - after, .end = side.size() - after};
}

struct Merger {
    std::string_view key;
    ThreeWay out;

    void conflict(const std::string& pointer, const Node& base, const Node& ours, const Node& theirs) {
        out.conflicts.push_back({.pointer = pointer, .base = base.dump(), .ours = ours.dump(), .theirs = theirs.dump()});
    }

    // `pointer` is where ours has (or would have) the value, as the edits before this one leave ours. Where an object or
    // an array is on both sides, it is merged inside, so the edits are the least that make ours the merge.
    void value(const std::string& pointer, const Node& base, const Node& ours, const Node& theirs) {
        if (same(ours, theirs) || same(base, theirs)) return;  // alike, or theirs as it was: ours stands
        if (ours && theirs && ours.is_object() && theirs.is_object() && (!base || base.is_object())) return object(pointer, base, ours, theirs);
        if (ours && theirs && ours.is_array() && theirs.is_array()) {
            const auto mine = keyed(ours, key), yours = keyed(theirs, key);
            const auto was = base ? keyed(base, key) : std::optional<std::vector<std::string>>(std::vector<std::string>{});
            if (mine && yours && was) return by_key(pointer, base, ours, theirs, *was, *mine, *yours);
            if (base && base.is_array() && base.size() == ours.size() && ours.size() == theirs.size()) {
                for (std::size_t index = 0; index < ours.size(); ++index) value(child(pointer, index), base[index], ours[index], theirs[index]);
                return;
            }
            if (base && base.is_array() && !same(base, ours) && by_place(pointer, base, ours, theirs)) return;
        }
        if (same(base, ours)) {  // ours as it was: theirs is taken
            if (!theirs) out.edits.push_back({.kind = Edit::Kind::remove, .pointer = pointer, .index = 0, .value = {}});
            else out.edits.push_back({.kind = Edit::Kind::set, .pointer = pointer, .index = 0, .value = theirs.dump()});
            return;
        }
        conflict(pointer, base, ours, theirs);
    }

    void object(const std::string& pointer, const Node& base, const Node& ours, const Node& theirs) {
        std::vector<std::string> names;
        for (const auto& [name, member] : ours.members()) names.push_back(name);
        for (const auto& [name, member] : theirs.members())
            if (!std::ranges::contains(names, name)) names.push_back(name);
        if (base)
            for (const auto& [name, member] : base.members())
                if (!std::ranges::contains(names, name)) names.push_back(name);
        for (const std::string& name : names) value(child(pointer, name), base ? base[name] : Node{}, ours[name], theirs[name]);
    }

    // Arrays without keys, of other lengths: theirs' run put in where ours left those elements alone. False: the runs
    // meet, or both put something in at one place.
    bool by_place(const std::string& pointer, const Node& base, const Node& ours, const Node& theirs) {
        const Run mine = run_of(base, ours), yours = run_of(base, theirs);
        const bool before = yours.until <= mine.from, after = yours.from >= mine.until;
        if (before == after) return false;
        const std::size_t at = before ? yours.from : yours.from - mine.until + mine.end;  // where the run is in ours
        const std::size_t there = yours.until - yours.from, wanted = yours.end - yours.from;
        if (there == wanted) {
            for (std::size_t index = 0; index < there; ++index)
                value(child(pointer, at + index), base[yours.from + index], ours[at + index], theirs[yours.from + index]);
            return true;
        }
        for (std::size_t index = 0; index < there; ++index) out.edits.push_back({.kind = Edit::Kind::remove, .pointer = child(pointer, at), .index = 0, .value = {}});
        for (std::size_t index = 0; index < wanted; ++index)
            out.edits.push_back({.kind = Edit::Kind::insert, .pointer = pointer, .index = at + index, .value = theirs[yours.from + index].dump()});
        return true;
    }

    void by_key(const std::string& pointer, const Node& base, const Node& ours, const Node& theirs, const std::vector<std::string>& was,
                const std::vector<std::string>& mine, const std::vector<std::string>& yours) {
        std::vector<std::string> now = mine;  // ours' elements as the edits leave them
        const auto place = [&](std::string_view name) { return static_cast<std::size_t>(std::ranges::find(now, name) - now.begin()); };
        // Taken out on one side.
        for (const std::string& name : was) {
            const bool in_mine = std::ranges::contains(mine, name), in_yours = std::ranges::contains(yours, name);
            const Node before = element(base, was, name);
            if (in_mine && !in_yours) {
                const Node kept = element(ours, mine, name);
                if (same(before, kept)) {
                    out.edits.push_back({.kind = Edit::Kind::remove, .pointer = child(pointer, place(name)), .index = 0, .value = {}});
                    std::erase(now, name);
                } else {
                    conflict(child(pointer, place(name)), before, kept, Node{});
                }
            } else if (!in_mine && in_yours && !same(before, element(theirs, yours, name))) {
                // Ours took it out, theirs changed it: the place is theirs' alone.
                const auto at = static_cast<std::size_t>(std::ranges::find(yours, name) - yours.begin());
                conflict(child(pointer, at), before, Node{}, element(theirs, yours, name));
                out.conflicts.back().in_theirs = true;
            }
        }
        // Kept on both: merged in place.
        for (const std::string& name : mine)
            if (std::ranges::contains(yours, name) && std::ranges::contains(now, name))
                value(child(pointer, place(name)), element(base, was, name), element(ours, mine, name), element(theirs, yours, name));
        // Theirs' new elements, after the one each follows in theirs (at the front when none does).
        for (std::size_t index = 0; index < yours.size(); ++index) {
            const std::string& name = yours[index];
            if (std::ranges::contains(was, name) || std::ranges::contains(mine, name)) continue;
            std::size_t at = 0;
            for (std::size_t before = index; before-- > 0;)
                if (const auto found = std::ranges::find(now, yours[before]); found != now.end()) {
                    at = static_cast<std::size_t>(found - now.begin()) + 1;
                    break;
                }
            out.edits.push_back({.kind = Edit::Kind::insert, .pointer = pointer, .index = at, .value = theirs[index].dump()});
            now.insert(now.begin() + static_cast<std::ptrdiff_t>(at), name);
        }
    }
};

}  // namespace

ThreeWay merge(const Node& base, const Node& ours, const Node& theirs, std::string_view key) {
    Merger merger{.key = key, .out = {}};
    merger.value("", base, ours, theirs);
    return std::move(merger.out);
}

namespace {

std::optional<std::size_t> index_of(std::string_view token) {
    std::size_t out = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), out);
    if (error != std::errc{} || end != token.data() + token.size() || token.empty()) return std::nullopt;
    return out;
}

// The value a token path leads to, or none.
nlohmann::ordered_json* walk(nlohmann::ordered_json& value, std::span<const std::string> path) {
    nlohmann::ordered_json* at = &value;
    for (const std::string& token : path) {
        if (at->is_object()) {
            const auto found = at->find(token);
            if (found == at->end()) return nullptr;
            at = &*found;
        } else if (at->is_array()) {
            const auto index = index_of(token);
            if (!index || *index >= at->size()) return nullptr;
            at = &(*at)[*index];
        } else {
            return nullptr;
        }
    }
    return at;
}

}  // namespace

std::expected<std::string, std::string> apply(std::string_view text, std::span<const Edit> edits) {
    auto value = nlohmann::ordered_json::parse(text, nullptr, false);
    if (value.is_discarded()) return std::unexpected(std::string("the text is not JSON"));
    for (const Edit& edit : edits) {
        const auto path = pointer_tokens(edit.pointer);
        const auto nowhere = [&] { return std::unexpected(std::format("{}: the edit's place is not in the text", edit.pointer)); };
        if (!path) return nowhere();
        auto given = edit.kind == Edit::Kind::remove ? nlohmann::ordered_json() : nlohmann::ordered_json::parse(edit.value, nullptr, false);
        if (given.is_discarded()) return std::unexpected(std::format("{}: the edit's value is not JSON", edit.pointer));
        if (edit.kind == Edit::Kind::insert) {
            nlohmann::ordered_json* array = walk(value, *path);
            if (!array || !array->is_array() || edit.index > array->size()) return nowhere();
            array->insert(array->begin() + static_cast<std::ptrdiff_t>(edit.index), std::move(given));
            continue;
        }
        if (path->empty()) {
            if (edit.kind == Edit::Kind::remove) return std::unexpected(std::string("the whole value cannot be taken out"));
            value = std::move(given);
            continue;
        }
        nlohmann::ordered_json* parent = walk(value, std::span(*path).first(path->size() - 1));
        if (!parent) return nowhere();
        const std::string& last = path->back();
        if (parent->is_object()) {
            if (edit.kind == Edit::Kind::set) (*parent)[last] = std::move(given);
            else if (parent->erase(last) == 0) return nowhere();
        } else if (parent->is_array()) {
            const auto index = index_of(last);
            if (!index || *index >= parent->size()) return nowhere();
            if (edit.kind == Edit::Kind::set) (*parent)[*index] = std::move(given);
            else parent->erase(parent->begin() + static_cast<std::ptrdiff_t>(*index));
        } else {
            return nowhere();
        }
    }
    return value.dump();
}

}  // namespace mlibs::json
