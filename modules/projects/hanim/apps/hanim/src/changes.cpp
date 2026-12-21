// hanim.studio:changes — a JSON document subject's set, insert, remove and move (see changes.cppm).
module hanim.studio;

import std;
import openas;
import mcpplibs.os;
import mlibs.ts;

namespace hanim::studio::edit {

namespace {

// What a set replaced or a remove took out, by file and pointer, as its text was: the bytes an equal value is written
// back with there, so an undo restores the text (its line breaks and spacing), not a value written anew.
std::map<std::string, std::string>& replaced() {
    static std::map<std::string, std::string> kept;
    return kept;
}
std::mutex& replaced_mutex() {
    static std::mutex guard;
    return guard;
}

namespace os = mcpplibs::os;
namespace agent = meng::agent;

std::string parent_of(std::string_view at) { return std::string(at.substr(0, at.rfind('/'))); }
std::string last_of(std::string_view at) { return std::string(at.substr(at.rfind('/') + 1)); }

struct Address {
    std::string stem;
    std::vector<std::string> inside;
};
Address split(std::string_view address) {
    Address out;
    for (const auto part : std::views::split(address, '/')) {
        const std::string_view word(part.begin(), part.end());
        if (out.stem.empty() && out.inside.empty()) out.stem = word;
        else out.inside.emplace_back(word);
    }
    return out;
}

}  // namespace

std::expected<std::string, std::string> assign(std::string_view text, std::string_view pointer, std::string_view value) {
    namespace source = mlibs::ts::source;
    if (value != "null" || pointer.empty()) return source::set(text, pointer, value);
    const auto parent = source::value_at(text, pointer.substr(0, pointer.rfind('/')));
    if (!parent || (!parent->starts_with('{') && !parent->starts_with('['))) return std::unexpected(std::format("`{}` leads nowhere", pointer));
    if (parent->starts_with('[')) return std::unexpected(std::format("`{}` is an element: take it out with remove, not null", pointer));
    if (!source::value_at(text, pointer)) return std::string(text);  // absent, and to be absent
    return source::remove(text, pointer);
}

void change(const JsonSubject& subject, std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    const auto refuse = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    const auto op = [&](std::string_view verb) { return std::format("{}.{}", subject.name, verb); };
    const std::string verb = std::string(operation.substr(operation.find('.') + 1));
    const auto file_of = [&](std::string_view given) {
        std::filesystem::path file = os::fs::from_utf8(given);
        if (!subject.directory.empty() && file.is_relative()) file = subject.directory / file;
        return file;
    };
    // Where: `node` (a designed subject's address), or `file` and `pointer`.
    std::string file, pointer;
    const auto node = request["node"].text();
    std::optional<mlibs::json::Document> parsed;
    if (node) {
        if (subject.directory.empty()) return refuse("`node` names a node of a designed subject: give `file` and `pointer` here");
        const Address address = split(*node);
        file = address.stem + std::string(subject.suffix);
        auto text = os::fs::read(file_of(file));
        if (!text) return answer.fail(openas::error_code::not_found, std::format("no {} `{}` here (ask `tree`)", subject.name, address.stem));
        auto document = mlibs::json::Document::parse(*text, file);
        if (!document) return refuse(std::format("{} does not read: {}", file, document.error().text()));
        const auto located = subject.locate(document->root(), address.stem, address.inside);
        if (!located) return answer.fail(openas::error_code::not_found, located.error());
        pointer = located->pointer;
        if (verb == "insert") {
            if (!located->inside) return refuse(std::format("`{}` takes nothing inside it: insert into a section or a node that holds others", *node));
            pointer = *located->inside;
        }
        if (verb == "set") {
            const auto property = request["property"].text();
            if (!property || property->empty()) return refuse("`node` is given with `property`, the name `props` gives");
            pointer += "/" + *property;
        }
        parsed = std::move(*document);
    } else {
        file = request["file"].text().value_or("");
        pointer = request["pointer"].text().value_or("");
        if (file.empty() || pointer.empty()) return refuse(std::format("`{}` names where: `node`, or `file` and `pointer`", operation));
    }
    const auto path = file_of(file);
    auto read_text = os::fs::read(path);
    if (!read_text) return answer.fail(openas::error_code::not_found, std::format("cannot read {}: {}", file, read_text.error().message()));
    const std::string text(std::move(*read_text));
    // A list made when the first item goes in.
    std::string current = text;
    if (verb == "insert" && !mlibs::ts::source::value_at(current, pointer)) {
        auto made = assign(current, pointer, "[]");
        if (!made) return refuse(made.error());
        current = std::move(*made);
    }
    const std::string before = std::string(mlibs::ts::source::value_at(current, pointer).value_or("null"));
    std::expected<std::string, std::string> changed = std::unexpected(std::string());
    std::string said;
    if (verb == "set") {
        const auto value = request["value"];
        if (!value) return refuse(std::format("`{}` needs `value` (null: an optional member taken out)", operation));
        // A value equal to one this place had before is written as its text was (its line breaks and spacing): an
        // undo gives the file back its bytes, not a re-written value.
        const std::string key = std::format("{}#{}", mcpplibs::os::fs::generic_utf8(path), pointer);
        std::string written = value.dump();
        {
            std::scoped_lock lock(replaced_mutex());
            if (const auto kept = replaced().find(key); kept != replaced().end())
                if (auto old = mlibs::json::Document::parse(kept->second, "kept"); old && old->root().dump() == written) written = kept->second;
            if (replaced().size() > 4096) replaced().clear();
            replaced()[key] = before;
        }
        changed = assign(current, pointer, written);
        said = std::format(R"({{"file":{},"pointer":{},"before":{},"value":{}}})", agent::json_text(file), agent::json_text(pointer), before, value.dump());
    } else if (verb == "insert") {
        const auto value = request["value"];
        if (!value) return refuse(std::format("`{}` needs `value`", operation));
        const auto array = mlibs::ts::source::value_at(current, pointer);
        const std::size_t length =
            array ? mlibs::json::Document::parse(*array, "array").transform([](const mlibs::json::Document& one) { return one.root().size(); }).value_or(0) : 0;
        const auto index = static_cast<std::size_t>(std::clamp<std::int64_t>(request["index"].integer().value_or(static_cast<std::int64_t>(length)), 0, static_cast<std::int64_t>(length)));
        // An element equal to the one taken out of this place is put back as its text was (an undo's insert).
        std::string written = value.dump();
        {
            std::scoped_lock lock(replaced_mutex());
            const auto kept = replaced().find(std::format("{}#{}/{}", mcpplibs::os::fs::generic_utf8(path), pointer, index));
            if (kept != replaced().end())
                if (auto old = mlibs::json::Document::parse(kept->second, "kept"); old && old->root().dump() == written) written = kept->second;
        }
        changed = mlibs::ts::source::insert(current, pointer, index, written);
        said = std::format(R"({{"file":{},"pointer":{},"value":{}}})", agent::json_text(file), agent::json_text(std::format("{}/{}", pointer, index)), value.dump());
    } else if (verb == "remove") {
        {
            std::scoped_lock lock(replaced_mutex());
            if (replaced().size() > 4096) replaced().clear();
            replaced()[std::format("{}#{}", mcpplibs::os::fs::generic_utf8(path), pointer)] = before;
        }
        changed = mlibs::ts::source::remove(current, pointer);
        said = std::format(R"({{"file":{},"pointer":{},"before":{}}})", agent::json_text(file), agent::json_text(pointer), before);
    } else if (verb == "move") {
        std::string to = request["to"].text().value_or("");
        if (const auto into = request["into"].text()) {
            if (!parsed) return refuse("`into` goes with `node`; with `file` and `pointer`, give the array `to`");
            const Address address = split(*into);
            const auto located = subject.locate(parsed->root(), address.stem, address.inside);
            if (!located) return answer.fail(openas::error_code::not_found, located.error());
            if (!located->inside) return refuse(std::format("`{}` takes nothing inside it", *into));
            to = *located->inside;
        }
        if (to.empty()) return refuse(std::format("`{}` names where it goes: `into` (a node) or `to` (an array's pointer)", operation));
        const auto index = request["index"].integer();
        if (!index || *index < 0) return refuse(std::format("`{}` needs `index`, 0 or more", operation));
        changed = mlibs::ts::source::move(current, pointer, to, static_cast<std::size_t>(*index));
        said = std::format(R"({{"file":{},"from":{},"to":{},"index":{}}})", agent::json_text(file), agent::json_text(pointer), agent::json_text(to), *index);
    } else {
        return answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the {}'s changes (set, insert, remove, move)", operation, subject.name));
    }
    if (!changed) return refuse(changed.error());
    // The whole document is read before anything is written: what is kept always reads.
    if (auto why = subject.refused(*changed, file)) return refuse(std::format("{} would not read: {}", file, *why));
    if (*changed != text)
        if (auto written = os::fs::write_atomic(path, *changed); !written) return answer.fail(openas::error_code::failed, std::format("{}: {}", file, written.error().message()));
    // What changed, by address, and the request that takes it back.
    const std::string where = node ? *node : file.substr(0, file.size() - std::min(file.size(), subject.suffix.size()));
    const auto in_file = [&](std::string_view at) { return std::format(R"("file":{},"pointer":{})", agent::json_text(file), agent::json_text(at)); };
    if (*changed != text && current != text) {
        // The list made for the insert goes with it.
        answer.changed(where, {}, "insert");
        answer.undo(std::format(R"({{"op":{},{},"value":null}})", agent::json_text(op("set")), in_file(pointer)));
    } else if (verb == "set") {
        answer.changed(where, node ? request["property"].text().value_or("") : pointer, "set", request["value"].dump());
        answer.undo(std::format(R"({{"op":{},{},"value":{}}})", agent::json_text(op("set")), in_file(pointer), before));
    } else if (verb == "insert") {
        auto said_document = mlibs::json::Document::parse(said, "said");
        answer.changed(where, {}, "insert");
        answer.undo(std::format(R"({{"op":{},{}}})", agent::json_text(op("remove")), in_file(said_document ? said_document->root()["pointer"].text().value_or("") : pointer)));
    } else if (verb == "remove") {
        answer.changed(where, {}, "remove");
        answer.undo(std::format(R"({{"op":{},"file":{},"pointer":{},"index":{},"value":{}}})", agent::json_text(op("insert")), agent::json_text(file),
                                agent::json_text(parent_of(pointer)), last_of(pointer), before));
    } else {
        auto moved = mlibs::json::Document::parse(said, "said");
        const std::string to = moved ? moved->root()["to"].text().value_or("") : std::string();
        const std::int64_t index = moved ? moved->root()["index"].integer().value_or(0) : 0;
        answer.changed(where, {}, "move");
        answer.undo(std::format(R"({{"op":{},{},"to":{},"index":{}}})", agent::json_text(op("move")), in_file(std::format("{}/{}", to, index)), agent::json_text(parent_of(pointer)),
                                last_of(pointer)));
    }
    answer.data(said);
    answer.result();
}

}  // namespace hanim::studio::edit
