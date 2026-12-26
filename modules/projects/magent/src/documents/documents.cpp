// meng.agent.documents — a kind's files in a directory, and their set, insert, remove and move (see documents.cppm).
module meng.agent.documents;

import std;
import openas;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.ts;
import meng.agent;

namespace meng::agent::documents {

namespace {

namespace os = mcpplibs::os;
namespace source = mlibs::ts::source;
using mlibs::json::Document;

// What every subject of files replaced in this process.
Replaced& replaced() {
    static Replaced kept;
    return kept;
}

std::string parent_of(std::string_view at) { return std::string(at.substr(0, at.rfind('/'))); }
std::string last_of(std::string_view at) { return std::string(at.substr(at.rfind('/') + 1)); }

// `pointer` once `array`'s items from `first` on are `by` places further on (an item put in before them, or taken out).
std::string shifted(const std::string& pointer, const std::string& array, std::size_t first, int by) {
    if (!pointer.starts_with(array + "/")) return pointer;
    const std::size_t begin = array.size() + 1, end = std::min(pointer.find('/', begin), pointer.size());
    const auto index = index_of(std::string_view(pointer).substr(begin, end - begin));
    if (!index || *index < first) return pointer;
    return std::format("{}/{}{}", array, static_cast<std::int64_t>(*index) + by, std::string_view(pointer).substr(end));
}

// Where an item is once moved, and the move that takes it back.
struct Moved {
    std::string pointer;          // it, now
    std::string back;             // the array it came from, now
    std::size_t index = 0;        // its place there, as that array is before the way back
};
// The item `from`, moved into the array `to` (which had `length` items) before its item `index`, both as they were
// before the move.
Moved moved(const std::string& from, const std::string& to, std::size_t index, std::size_t length) {
    const std::string array = parent_of(from);
    const std::size_t was = index_of(last_of(from)).value_or(0);
    std::size_t at = std::min(index, length);
    if (to == array && at > was) --at;
    const std::string into = shifted(to, array, was + 1, -1);
    Moved out{.pointer = std::format("{}/{}", into, at), .back = shifted(array, into, at, 1), .index = was};
    if (into == array && was > at) ++out.index;
    return out;
}

}  // namespace

Address split(std::string_view address) {
    Address out;
    for (const auto part : std::views::split(address, '/')) {
        const std::string_view word(part.begin(), part.end());
        if (out.stem.empty() && out.inside.empty()) out.stem = word;
        else out.inside.emplace_back(word);
    }
    return out;
}

std::optional<std::size_t> index_of(std::string_view word) {
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (word.empty() || error != std::errc{} || end != word.data() + word.size()) return std::nullopt;
    return value;
}

namespace {

bool bare(std::string_view key) {
    const auto letter = [](char one) { return (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || one == '_' || one == '$'; };
    return !key.empty() && letter(key.front()) && std::ranges::all_of(key, [&](char one) { return letter(one) || (one >= '0' && one <= '9'); });
}

std::uint64_t hash_of(std::string_view file, std::string_view value) { return mlibs::hash::Fnv1a{}.str(file).str(value).value(); }

}  // namespace

std::string inline_text(const mlibs::json::Node& value, bool module) {
    std::string out;
    if (value.is_array()) {
        for (const auto& item : value.items()) out += (out.empty() ? "" : ", ") + inline_text(item, module);
        return "[" + out + "]";
    }
    if (value.is_object()) {
        for (const auto& [key, member] : value.members())
            out += std::format("{}{}: {}", out.empty() ? "" : ", ", module && bare(key) ? key : json_text(key), inline_text(member, module));
        return out.empty() ? "{}" : "{ " + out + " }";
    }
    return value.dump();
}

void Replaced::keep(std::string_view file, std::string value, std::string text) {
    std::scoped_lock lock(mutex_);
    if (texts_.size() > 4096) texts_.clear();
    const std::uint64_t at = hash_of(file, value);
    texts_.insert_or_assign(at, Text{std::move(value), std::move(text)});
}

std::optional<std::string> Replaced::text(std::string_view file, std::string_view value) const {
    std::scoped_lock lock(mutex_);
    const auto kept = texts_.find(hash_of(file, value));
    return kept != texts_.end() && kept->second.value == value ? std::optional(kept->second.text) : std::nullopt;
}

void Replaced::step(std::string before, std::string_view after) {
    std::scoped_lock lock(mutex_);
    if (steps_.size() > 256) steps_.clear();
    steps_.insert_or_assign(mlibs::hash::Fnv1a{}.str(after).value(), std::move(before));
}

std::optional<std::string> Replaced::before(std::string_view text) const {
    std::scoped_lock lock(mutex_);
    const auto kept = steps_.find(mlibs::hash::Fnv1a{}.str(text).value());
    return kept == steps_.end() ? std::nullopt : std::optional(kept->second);
}

std::string Replaced::back(std::string now, std::string_view text, const std::function<bool(std::string_view, std::string_view)>& same) const {
    auto was = before(text);
    return was && *was != now && same(*was, now) ? std::move(*was) : std::move(now);
}

std::expected<std::string, std::string> assign(std::string_view text, std::string_view pointer, std::string_view value) {
    if (value != "null" || pointer.empty()) return source::set(text, pointer, value);
    const auto parent = source::value_at(text, parent_of(pointer));
    if (!parent || (!parent->starts_with('{') && !parent->starts_with('['))) return std::unexpected(std::format("`{}` leads nowhere", pointer));
    if (parent->starts_with('[')) return std::unexpected(std::format("`{}` is an element: take it out with remove, not null", pointer));
    if (!source::value_at(text, pointer)) return std::string(text);  // absent, and to be absent
    return source::remove(text, pointer);
}

// ── the files ──

std::filesystem::path Files::path(std::string_view file) const {
    std::filesystem::path at = os::fs::from_utf8(file);
    if (directory.empty() || at.is_absolute()) return at;
    const Folder own = folder();
    return own.takes(file) ? own.file(file) : directory / at;
}

std::expected<Document, std::string> Files::read(std::string_view text, std::string_view file) const {
    std::string json(text);
    if (value) {
        auto evaluated = value(text, file);
        if (!evaluated) return std::unexpected(evaluated.error());
        json = std::move(*evaluated);
    }
    auto document = Document::parse(json, std::string(file));
    if (!document) return std::unexpected(document.error().text());
    return std::move(*document);
}

std::expected<Document, std::string> Files::open(std::string_view stem) const {
    const std::string file = std::string(stem) + std::string(suffix);
    const auto text = disk_texts().text(path(file));
    if (!text) return std::unexpected(std::format("no {} `{}` here (ask `tree`)", name, stem));
    return read(text->text, file);
}

Folder Files::folder() const {
    return {.directory = directory, .holds = [suffix = suffix](std::string_view file) { return file.ends_with(suffix); }};
}

std::map<std::string, std::string> Files::texts() const { return folder().texts(); }

std::expected<std::string, std::string> Files::apply(const std::map<std::string, std::string>& given) const {
    Folder files = folder();
    for (const auto& [file, text] : given) {
        if (!files.takes(file)) return std::unexpected(std::format("{} is not a {} of this directory (<name>{})", file, name, suffix));
        if (const auto why = refused(text, file)) return std::unexpected(std::format("{} does not read: {}", file, *why));
    }
    return files.apply(given);
}

std::uint64_t Files::hash() const { return folder().hash(); }

// ── a change ──

namespace {

// The same value, whatever the order of an object's members (one taken out and put back is its object's last).
bool same(const mlibs::json::Node& one, const mlibs::json::Node& other) {
    if (one.is_object() && other.is_object()) {
        const auto left = one.members_by_key(), right = other.members_by_key();
        return std::ranges::equal(left, right, [](const auto& a, const auto& b) { return a.first == b.first && same(a.second, b.second); });
    }
    if (one.is_array() && other.is_array()) return std::ranges::equal(one.items(), other.items(), same);
    return one.dump() == other.dump();
}

struct Refusal {
    std::string_view code;
    std::string      text;
};
std::unexpected<Refusal> refuse(std::string text) { return std::unexpected(Refusal{openas::error_code::invalid_argument, std::move(text)}); }
std::unexpected<Refusal> missing(std::string text) { return std::unexpected(Refusal{openas::error_code::not_found, std::move(text)}); }

// The document a request changes: its text as the changes so far leave it, and its value.
struct Draft {
    std::string           file;
    std::filesystem::path path;
    std::string           text;
    std::optional<Document> value;  // of `text`
};

std::expected<Draft, Refusal> open_draft(const Files& files, std::string_view operation, const mlibs::json::Node& asked) {
    const auto node = asked["node"].text();
    if (node && files.directory.empty()) return refuse("`node` names a node of a designed subject: give `file` and `pointer` here");
    Draft out;
    const std::string stem = node ? split(*node).stem : std::string();
    out.file = node ? stem + std::string(files.suffix) : asked["file"].text().value_or("");
    if (out.file.empty()) return refuse(std::format("`{}` names where: `node`, or `file` and `pointer`", operation));
    out.path = files.path(out.file);
    auto read = os::fs::read(out.path);
    if (!read) return missing(node ? std::format("no {} `{}` here (ask `tree`)", files.name, stem) : std::format("cannot read {}: {}", out.file, read.error().message()));
    out.text = std::move(*read);
    auto value = files.read(out.text, out.file);
    if (!value) return refuse(std::format("{} does not read: {}", out.file, value.error()));
    out.value.emplace(std::move(*value));
    return out;
}

// A change made: what the answer says of it (JSON), and the requests that take it back, in the order to send them.
struct Made {
    std::string              said;
    std::vector<std::string> undo;
};

// `verb` as `asked`, on the draft.
std::expected<Made, Refusal> make(const Files& files, Draft& draft, std::string_view verb, const mlibs::json::Node& asked) {
    const auto operation = [&] { return std::format("{}.{}", files.name, verb); };
    const auto& locate = files.locate;
    const mlibs::json::Node root = draft.value->root();
    const auto node = asked["node"].text();
    std::string pointer;
    if (node) {
        const Address address = split(*node);
        const auto located = locate(root, address.stem, address.inside);
        if (!located) return missing(located.error());
        pointer = located->pointer;
        if (verb == "insert") {
            if (!located->inside) return refuse(std::format("`{}` takes nothing inside it: insert into a section or a node that holds others", *node));
            pointer = *located->inside;
        }
        if (verb == "set") {
            const auto property = asked["property"].text();
            if (!property || property->empty()) return refuse("`node` is given with `property`, the name `props` gives");
            pointer += "/" + *property;
        }
    } else {
        pointer = asked["pointer"].text().value_or("");
        if (pointer.empty()) return refuse(std::format("`{}` names where: `node`, or `file` and `pointer`", operation()));
    }
    // A copy (an insert `from` a node, of this document or another of the directory): that node's value, and its text as
    // written, under a name of its own in the list it goes into.
    std::optional<Document> copied;
    std::string copied_text;
    bool elsewhere = false;  // copied from another document
    if (const auto from = asked["from"].text(); from && verb == "insert") {
        if (!node) return refuse("`from` goes with `node`: the node the copy is put into");
        const Address source_address = split(*from);
        // This document as the changes so far leave it, another as it is on disk.
        std::string other_text;
        std::optional<Document> other;
        elsewhere = source_address.stem != split(*node).stem;
        if (elsewhere) {
            const std::string file = source_address.stem + std::string(files.suffix);
            auto read = os::fs::read(files.path(file));
            if (!read) return missing(std::format("no {} `{}` here (ask `tree`)", files.name, source_address.stem));
            other_text = std::move(*read);
            auto evaluated = files.read(other_text, file);
            if (!evaluated) return refuse(std::format("{} does not read: {}", file, evaluated.error()));
            other.emplace(std::move(*evaluated));
        }
        const mlibs::json::Node source_root = elsewhere ? other->root() : root;
        const auto source_at = locate(source_root, source_address.stem, source_address.inside);
        if (!source_at) return missing(source_at.error());
        const mlibs::json::Node item = source_root.at(source_at->pointer);
        if (!item || !item.is_object()) return refuse(std::format("`{}` is no item of a list: it is not copied", *from));
        const std::string_view key = item["id"].text() ? "id" : item["name"].text() ? "name" : "";
        std::string json = item.dump();
        copied_text = std::string(source::value_at(elsewhere ? other_text : draft.text, source_at->pointer).value_or(json));
        if (!key.empty()) {
            const mlibs::json::Node list = root.at(pointer);
            const auto taken = [&](std::string_view one) { return list.is_array() && std::ranges::any_of(list.items(), [&](const auto& each) { return each[key].text() == one; }); };
            const std::string wanted = *item[key].text();
            std::string name = wanted;
            for (int counter = 2; taken(name); ++counter) name = std::format("{}-{}", wanted, counter);
            if (name != wanted) {
                const std::string inside = std::format("/{}", key);
                json = source::set(json, inside, json_text(name)).value_or(json);
                copied_text = source::set(copied_text, inside, json_text(name)).value_or(json);
            }
        }
        auto parsed = Document::parse(json, "copy");
        if (!parsed) return refuse(parsed.error().text());
        copied = std::move(*parsed);
    }
    const auto value = copied ? copied->root() : asked["value"];
    if ((verb == "set" || verb == "insert") && !value)
        return refuse(std::format("`{}` needs `value`{}", operation(), verb == "set" ? " (null: an optional member taken out)" : ""));

    // What is there now, as JSON and as its text is: kept, to be written as it was wherever its value is put again.
    const std::string& text = draft.text;
    const std::string  kept_as = os::fs::generic_utf8(draft.path);
    const auto now = root.at(pointer);
    const std::string was = now ? now.dump() : std::string("null");
    const auto written_as = source::value_at(text, pointer);
    const auto keep = [&] {
        if (written_as && now) replaced().keep(kept_as, was, std::string(*written_as));
    };
    const auto text_of = [&](const mlibs::json::Node& one) {
        if (auto kept = replaced().text(kept_as, one.dump())) return std::move(*kept);
        return inline_text(one, static_cast<bool>(files.value));
    };
    // A request of this file: its operation and the members after the file.
    const auto request = [&](std::string_view back, const std::string& members) { return std::format(R"({{"op":"{}.{}","file":{},{}}})", files.name, back, json_text(draft.file), members); };
    const std::string at = std::format(R"("pointer":{})", json_text(pointer));
    const auto put_back = [&] { return request("set", std::format(R"({},"value":{})", at, was)); };

    std::expected<std::string, std::string> changed = std::unexpected(std::string());
    Made made;
    if (verb == "set") {
        const std::string written = text_of(value);
        keep();
        // A value it has already: written as it is, computed or not.
        changed = now && same(now, value) ? std::expected<std::string, std::string>(text) : assign(text, pointer, written);
        made.said = std::format(R"({},"before":{},"value":{})", at, was, value.dump());
        made.undo = {put_back()};
    } else if (verb == "insert") {
        const auto length = static_cast<std::int64_t>(now.is_array() ? now.size() : now ? 1 : 0);
        const auto index = std::clamp<std::int64_t>(asked["index"].integer().value_or(length), 0, length);
        std::string item;
        const auto put = [&](const std::string& written) {
            item = std::format("{}/{}", pointer, index);
            if (!now) {
                // Where one stands alone or a list may be, the first is written alone; elsewhere its list is made with it. Both go with it.
                const bool alone = files.one_or_list && files.one_or_list(pointer);
                changed = assign(text, pointer, alone ? written : std::format("[{}]", written));
                if (alone) item = pointer;
                made.undo = {put_back()};
            } else if (!now.is_array() && written_as && files.one_or_list && files.one_or_list(pointer)) {
                keep();  // a list of the one there and this
                changed = assign(text, pointer, index == 0 ? std::format("[{}, {}]", written, *written_as) : std::format("[{}, {}]", *written_as, written));
                made.undo = {put_back()};
            } else {
                changed = source::insert(text, pointer, static_cast<std::size_t>(index), written);
                made.undo = {request("remove", std::format(R"("pointer":{})", json_text(item)))};
            }
        };
        put(copied ? copied_text : text_of(value));
        // Another document's source that does not give its value here (a name not known here): the values it gave.
        std::string note;
        if (elsewhere && changed)
            if (const auto after = files.read(*changed, draft.file); !after || !same(after->root().at(item), value)) {
                note = as_values(after ? std::string() : after.error());
                put(text_of(value));
            }
        made.said = std::format(R"("pointer":{},"value":{}{})", json_text(item), value.dump(), note);
    } else if (verb == "remove") {
        keep();
        changed = source::remove(text, pointer);
        made.said = std::format(R"({},"before":{})", at, was);
        made.undo = {root.at(parent_of(pointer)).is_array() ? request("insert", std::format(R"("pointer":{},"index":{},"value":{})", json_text(parent_of(pointer)), last_of(pointer), was))
                                                            : put_back()};
    } else if (verb == "rename") {
        const auto to = asked["to"].text();
        if (!to || to->empty()) return refuse(std::format("`{}` needs `to`, the new name", operation()));
        changed = source::rename(text, pointer, *to);
        const std::string named = std::format("{}/{}", parent_of(pointer), mlibs::json::escape(*to));
        made.said = std::format(R"("from":{},"pointer":{})", json_text(pointer), json_text(named));
        made.undo = {request("rename", std::format(R"("pointer":{},"to":{})", json_text(named), json_text(last_of(pointer))))};
    } else {
        std::string to = asked["to"].text().value_or("");
        if (const auto into = asked["into"].text()) {
            if (!node) return refuse("`into` goes with `node`; with `file` and `pointer`, give the array `to`");
            const Address target = split(*into);
            if (target.stem != split(*node).stem) return refuse(std::format("`{}` is in another document: a move stays in its own", *into));
            const auto located = locate(root, target.stem, target.inside);
            if (!located) return missing(located.error());
            if (!located->inside) return refuse(std::format("`{}` takes nothing inside it", *into));
            to = *located->inside;
        }
        if (to.empty()) return refuse(std::format("`{}` names where it goes: `into` (a node) or `to` (an array's pointer)", operation()));
        const auto index = asked["index"].integer();
        if (!index || *index < 0) return refuse(std::format("`{}` needs `index`, 0 or more", operation()));
        // A list the document has not is made for its first item, and goes with it.
        const bool listed = static_cast<bool>(root.at(to));
        changed = (listed ? std::expected<std::string, std::string>(text) : assign(text, to, "[]")).and_then([&](const std::string& with) {
            return source::move(with, pointer, to, static_cast<std::size_t>(*index));
        });
        const Moved now_at = moved(pointer, to, static_cast<std::size_t>(*index), root.at(to).size());
        made.said = std::format(R"("from":{},"to":{},"index":{},"pointer":{})", json_text(pointer), json_text(to), *index, json_text(now_at.pointer));
        made.undo = {request("move", std::format(R"("pointer":{},"to":{},"index":{})", json_text(now_at.pointer), json_text(now_at.back), now_at.index))};
        if (!listed) made.undo.push_back(request("set", std::format(R"("pointer":{},"value":null)", json_text(to))));
    }
    if (!changed) return refuse(changed.error());
    draft.text = std::move(*changed);
    // Its value is read again for the change after this one, or for what is said once all are made.
    auto after = files.read(draft.text, draft.file);
    if (!after) return refuse(std::format("{} would not read: {}", draft.file, after.error()));
    draft.value.emplace(std::move(*after));
    return made;
}

}  // namespace

bool same_value(std::string_view one, std::string_view other) {
    const auto first = Document::parse(one, "one"), second = Document::parse(other, "other");
    return first && second && same(first->root(), second->root());
}

std::string called(std::string_view address) {
    if (const auto hash = address.rfind('#'); hash != std::string_view::npos) return std::string(address.substr(hash + 1));
    if (!address.ends_with(".ts")) return std::string(address);
    std::string_view file = address.substr(address.rfind('/') + 1);
    return std::string(file.substr(0, file.find('.')));
}

std::string as_values(std::string_view why) {
    constexpr std::string_view undefined = " is not defined";
    std::string_view name;
    if (const std::size_t end = why.find(undefined); end != std::string_view::npos) {
        std::size_t begin = end;
        while (begin > 0 && why[begin - 1] != ' ' && why[begin - 1] != ':') --begin;
        name = why.substr(begin, end - begin);
        if (name.size() > 2 && name.front() == '\'' && name.back() == '\'') name = name.substr(1, name.size() - 2);
    }
    if (name.empty()) return R"(,"copied_as_values":"its source does not give the same there")";
    return std::format(R"(,"copied_as_values":{},"unknown":{})", json_text(std::format("`{}` is not known there", name)), json_text(name));
}

std::vector<std::string> addresses_in(Design& design, std::string_view address) {
    std::vector<std::string> out;
    if (const auto nodes = design.children(address))
        for (const DesignNode& node : *nodes) out.push_back(node.address);
    return out;
}

Placing::Placing(Inside inside, std::span<const mlibs::json::Node> asked) : inside_(std::move(inside)) {
    for (const mlibs::json::Node& one : asked) {
        const std::string op = one["op"].text().value_or("");
        const auto node = one["node"].text(), into = one["into"].text();
        const bool insert = op.ends_with(".insert") && node, move = op.ends_with(".move") && node && into;
        One& out = asked_.emplace_back();
        if (!inside_ || !(insert || move)) continue;
        out = {.holder = insert ? *node : *into, .was = insert ? std::string() : *node, .name = {}, .index = one["index"].integer(), .insert = insert};
        for (const std::string_view key : {std::string_view("id"), std::string_view("name")})
            if (out.name.empty()) out.name = one["value"][key].text().value_or("");
        if (!before_.contains(out.holder)) before_.emplace(out.holder, inside_(out.holder));
    }
}

std::string Placing::now(std::size_t index) {
    const One& one = asked_[index];
    if (one.holder.empty()) return {};
    const auto by_place = index_of(last_of(one.was));
    if (!one.insert && !by_place) return std::format("{}/{}", one.holder, last_of(one.was));  // it keeps its name
    const std::vector<std::string> after = inside_(one.holder);
    if (after.empty()) return {};
    const auto last = static_cast<std::int64_t>(after.size()) - 1;
    if (asked_.size() == 1) {
        std::int64_t at = one.index.value_or(last);
        if (!one.insert && parent_of(one.was) == one.holder && at > static_cast<std::int64_t>(*by_place)) --at;  // those between moved up
        return after[static_cast<std::size_t>(std::clamp<std::int64_t>(at, 0, last))];
    }
    if (!one.insert) return {};
    // Of several: the new one of its name, else the next that was not there.
    auto fresh = fresh_.find(one.holder);
    if (fresh == fresh_.end()) {
        fresh = fresh_.emplace(one.holder, after).first;
        std::erase_if(fresh->second, [&](const std::string& address) { return std::ranges::contains(before_.at(one.holder), address); });
    }
    if (fresh->second.empty()) return {};
    auto found = std::ranges::find(fresh->second, one.name, [](const std::string& address) { return last_of(address); });
    if (found == fresh->second.end()) found = fresh->second.begin();
    std::string out = std::move(*found);
    fresh->second.erase(found);
    return out;
}

void Files::change(std::string_view operation, const Request& request, Answer& answer, const Placing::Inside& inside) const {
    const std::string edit = std::format("{}.edit", name);
    const bool several = operation == edit;
    std::vector<mlibs::json::Node> asked{request.document->root()};
    if (several) {
        asked = request["edits"].items();
        if (asked.empty())
            return answer.fail(openas::error_code::invalid_argument, std::format(R"(`edits` lists the changes in order, each a request of {0}.set, .insert, .remove or .move: [{{"op":"{0}.set","node":…,"property":…,"value":…}}, …])", name));
    }
    Placing              placing(inside, asked);
    std::optional<Draft> draft;
    std::string          before;
    std::vector<Made>    done;
    const auto work = [&](const mlibs::json::Node& one, std::string_view op) -> std::expected<void, Refusal> {
        const std::string verb(op.substr(op.find('.') + 1));
        if (op != std::format("{}.{}", name, verb) || !std::ranges::contains(std::array<std::string_view, 5>{"set", "insert", "remove", "move", "rename"}, verb))
            return missing(std::format("`{}` is not one of the {}'s changes (set, insert, remove, move)", op, name));
        if (!draft) {
            auto opened = open_draft(*this, op, one);
            if (!opened) return std::unexpected(std::move(opened.error()));
            draft.emplace(std::move(*opened));
            before = draft->text;
        } else if (const auto node = one["node"].text(); (node ? split(*node).stem + std::string(suffix) : one["file"].text().value_or("")) != draft->file) {
            return refuse(std::format("an edit's changes are of one document ({}): one {}.edit a document", draft->file, name));
        }
        std::vector<std::string> made_of;
        if (steps) {
            auto worked_out = steps(verb, one, draft->value->root());
            if (!worked_out) return refuse(worked_out.error());
            made_of = std::move(*worked_out);
        }
        if (made_of.empty()) {
            auto made = make(*this, *draft, verb, one);
            if (!made) return std::unexpected(std::move(made.error()));
            done.push_back(std::move(*made));
            return {};
        }
        for (const std::string& step : made_of) {
            const auto read = Document::parse(step, "step");
            if (!read) return refuse(read.error().text());
            const std::string of = read->root()["op"].text().value_or("");
            auto made = make(*this, *draft, std::string_view(of).substr(of.find('.') + 1), read->root());
            if (!made) return std::unexpected(std::move(made.error()));
            done.push_back(std::move(*made));
        }
        return {};
    };
    for (std::size_t index = 0; index < asked.size(); ++index)
        if (const auto worked = work(asked[index], several ? std::string_view(asked[index]["op"].text().value_or("")) : operation); !worked)
            return answer.fail(worked.error().code, several ? std::format("edits/{}: {}", index, worked.error().text) : worked.error().text);

    // The change before taken back is the text before it.
    std::string& text = draft->text;
    text = replaced().back(std::move(text), before, [&](std::string_view was, std::string_view) {
        const auto then = read(was, draft->file);
        return then && same(then->root(), draft->value->root());
    });
    // The whole document is read before anything is written: what is kept always reads.
    if (const auto why = refused(text, draft->file)) return answer.fail(openas::error_code::invalid_argument, std::format("{} would not read: {}", draft->file, *why));
    if (text != before) {
        if (const auto written = os::fs::write_atomic(draft->path, text); !written)
            return answer.fail(openas::error_code::failed, std::format("{}: {}", draft->file, written.error().message()));
        replaced().step(before, text);
    }

    // What changed, by address, for the book of changes; what was done, and the request that takes it back: several are
    // an edit, the last change's first.
    for (std::size_t index = 0; index < asked.size(); ++index) {
        const mlibs::json::Node& one = asked[index];
        const auto node = one["node"].text();
        const std::string op = several ? one["op"].text().value_or("") : std::string(operation);
        const std::string verb = op.substr(op.find('.') + 1);
        const std::string address = node ? *node : draft->file.substr(0, draft->file.size() - std::min(draft->file.size(), suffix.size()));
        const std::string now = placing.now(index);
        if (verb == "set") answer.changed(address, one[node ? "property" : "pointer"].text().value_or(""), verb, one["value"].dump());
        else if (verb == "insert") answer.changed(now.empty() ? address : now, {}, verb);
        else answer.changed(address, {}, verb, now.empty() || now == address ? std::string() : json_text(now));
    }
    std::string said, back;
    std::size_t backs = 0;
    for (const Made& one : done) said += std::format("{}{}{}{}", said.empty() ? "" : ",", done.size() > 1 ? "{" : "", one.said, done.size() > 1 ? "}" : "");
    for (const Made& one : done | std::views::reverse)
        for (const std::string& request_back : one.undo) back += (backs++ ? "," : "") + request_back;
    const std::string undo = backs == 1 ? back : std::format(R"({{"op":"{}","edits":[{}]}})", edit, back);
    answer.undo(undo);
    answer.data(done.size() > 1 ? std::format(R"({{"file":{},"edits":[{}],"undo":{}}})", json_text(draft->file), said, undo)
                                : std::format(R"({{"file":{},{},"undo":{}}})", json_text(draft->file), said, undo));
    answer.result();
}

std::optional<Design::Place> Files::place_of(const Request& request) const {
    // An edit's: the node every one of its changes is at or inside (an insert's is not known before it is done).
    if (request.op == std::format("{}.edit", name)) {
        std::optional<std::vector<std::string>> common;
        for (const auto& edit : request["edits"].items()) {
            const auto node = edit["node"].text();
            if (!node || edit["op"].text() == std::format("{}.insert", name)) continue;
            const Address address = split(*node);
            std::vector<std::string> words{address.stem};
            words.append_range(address.inside);
            if (!common) common = std::move(words);
            else common->resize(static_cast<std::size_t>(std::ranges::mismatch(*common, words).in1 - common->begin()));
        }
        if (!common || common->empty()) return std::nullopt;
        std::string address;
        for (const std::string& word : *common) address += (address.empty() ? "" : "/") + word;
        return Design::Place{.address = std::move(address), .property = {}, .reach = {}};
    }
    const auto node = request["node"].text();
    if (!node || request.op == std::format("{}.insert", name)) return std::nullopt;
    return Design::Place{.address = *node, .property = request["property"].text().value_or(""), .reach = {}};
}

DesignProperty Files::property(std::string_view node, std::string_view property, ValueType type, const mlibs::json::Node& now, bool optional, std::string values) const {
    DesignProperty out{.name = std::string(property), .type = type, .value = now ? now.dump() : std::string("null"), .values = std::move(values)};
    out.optional = optional;
    if (type == ValueType::duration) out.unit = "s", out.minimum = 0.0;
    out.write = std::format(R"({{"op":"{}.set","node":{},"property":{},"value":{{"$value":{{}}}}}})", name, json_text(node), json_text(property));
    return out;
}

}  // namespace meng::agent::documents
