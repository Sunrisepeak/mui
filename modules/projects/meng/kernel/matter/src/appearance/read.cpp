// An appearance from its JSON snapshot — what a *.appearance.xdef.ts data module evaluates to (D-139):
//
//   {"appearance": {
//     "phases":    {"granular": {"color": "#b9a377", "grain": 0.16}},
//     "materials": {"wood": {"color": "#8a5a2b", "grain": 0.12}},
//     "states":    [{"name": "charred", "by": "burned", "to": "fuel", "color": "#17120f", "mix": 0.85},
//                   {"name": "glows", "by": "temperature", "from": 800, "to": 1600, "color": "#ff5a14", "emits": true,
//                    "of": ["solid", "granular"]}],
//     "nothing":   "#00000000"
//   }}
//
// Every problem is said by its pointer and placed in the text.
module meng.matter.appearance;

import std;
import mlibs.xdef;
import mlibs.error;
import mlibs.json.reader;
import meng.matter;
import :standard_appearance_snapshot;

namespace meng::matter {
namespace {

using mlibs::json::Document;
using mlibs::json::Node;
using mlibs::json::Problem;

struct Reading : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;

    // {"wood": {"color": "#8a5a2b", "grain": 0.12}}: a base look by name.
    [[nodiscard]] std::vector<BaseSpec> bases(const Node& node, std::string_view what) {
        std::vector<BaseSpec> out;
        for (const auto& [name, look] : members(node, what))
            if (object(look, {"color", "grain"}, std::format("the look of `{}`", name)))
                out.push_back({name, text(look["color"], "`color`").value_or(""), number(look["grain"], "`grain`")});
        return out;
    }
};

// The node a pointer names, as far as the document has it.
[[nodiscard]] Node node_at(Node from, std::string_view pointer) {
    Node at = from;
    while (!pointer.empty() && pointer.front() == '/') {
        pointer.remove_prefix(1);
        const std::size_t end = pointer.find('/');
        const std::string token(pointer.substr(0, end));
        pointer = end == std::string_view::npos ? std::string_view{} : pointer.substr(end);
        Node next;
        if (at.is_array()) {
            std::size_t index = 0;
            if (std::from_chars(token.data(), token.data() + token.size(), index).ec == std::errc{}) next = at[index];
        } else {
            next = at[token];
        }
        if (!next) break;
        at = next;
    }
    return at;
}

struct Parsed {
    Document   document;
    Appearance appearance;
};

[[nodiscard]] std::expected<Parsed, std::vector<Problem>> parse(std::string_view text, std::string_view file) {
    auto document = Document::parse(text, std::string(file));
    if (!document) return std::unexpected(std::vector<Problem>{document.error()});
    Reading reader(*document);
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(document->root()["$format"].text(), "appearance", 1)) {
        reader.say(document->root()["$format"] ? document->root()["$format"] : document->root(), *wrong);
        return std::unexpected(std::move(reader.problems));
    }
    const Node root = document->root()["appearance"];
    if (!root || !root.is_object()) {
        reader.say(document->root(), "an appearance is {\"appearance\": {phases, materials, states}}: what `defineAppearance` evaluates to");
        return std::unexpected(std::move(reader.problems));
    }
    reader.object(root, {"phases", "materials", "states", "nothing"}, "an appearance");
    Appearance appearance;
    appearance.phases = reader.bases(root["phases"], "`phases`");
    appearance.materials = reader.bases(root["materials"], "`materials`");
    appearance.nothing = reader.text(root["nothing"], "`nothing`").value_or("");
    for (const Node& node : reader.list(root["states"], "`states`")) {
        if (!node.is_object()) {
            reader.say(node, "a state is an object: {by, from, to, color …}");
            appearance.states.emplace_back();  // keeps the states' places
            continue;
        }
        reader.object(node, {"name", "by", "from", "to", "color", "mix", "emits", "rough", "of"}, "a state");
        StateSpec state;
        state.name = reader.text(node["name"], "`name`").value_or("");
        state.by = reader.text(node["by"], "`by`").value_or("");
        state.from = reader.number(node["from"], "`from`").value_or(0);
        if (const Node to = node["to"]) {
            if (const auto value = to.number()) state.to = *value;
            else if (const auto name = to.text()) state.to = *name;
            else reader.say(to, "`to` is a number in the channel's unit, or a property of the thing itself (\"fuel\")");
        } else {
            reader.say(node, "a state shows along a range: `to` says where it is all there");
        }
        state.color = reader.text(node["color"], "`color`").value_or("");
        if (!node["color"]) reader.say(node, "a state moves the colour toward one: `color`");
        state.mix = reader.number(node["mix"], "`mix`").value_or(1);
        state.emits = reader.boolean(node["emits"], "`emits`").value_or(state.emits);
        state.rough = reader.number(node["rough"], "`rough`");
        if (const Node of = node["of"]; of && !of.is_array()) reader.say(of, "`of` is a list of phases");
        for (const Node& phase : node["of"].items()) {
            if (const auto word = phase.text()) state.of.push_back(*word);
            else reader.say(phase, "a phase is a word: solid, soft, granular, liquid, gas");
        }
        appearance.states.push_back(std::move(state));
    }
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return Parsed{std::move(*document), std::move(appearance)};
}

}  // namespace

std::expected<Appearance, std::vector<mlibs::json::Problem>> read_appearance(std::string_view text, std::string_view file) {
    auto parsed = parse(text, file);
    if (!parsed) return std::unexpected(std::move(parsed.error()));
    return std::move(parsed->appearance);
}

std::expected<Look, std::vector<mlibs::json::Problem>> look_document(const Program& program, std::string_view text, std::string_view file) {
    auto parsed = parse(text, file);
    if (!parsed) return std::unexpected(std::move(parsed.error()));
    auto look = Look::prepare(program, parsed->appearance);
    if (look) return std::move(*look);
    // Said where it is written: the pointer's node, or the nearest thing above it the text has.
    const Failure& failure = look.error();
    const Node at = node_at(parsed->document.root()["appearance"], failure.where);
    Problem problem = parsed->document.problem(at, failure.message);
    problem.at = "/appearance" + failure.where;
    return std::unexpected(std::vector<Problem>{std::move(problem)});
}

std::expected<Look, std::vector<mlibs::json::Problem>> standard_look(const Program& program) {
    return look_document(program, standard_appearance_snapshot, "standard.appearance.xdef.json");
}

}  // namespace meng::matter
