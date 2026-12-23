// A definition from its JSON snapshot — what a *.matter.xdef.ts data module evaluates to (D-139):
//
//   {"matter": {
//     "columns":   {"viscosity": {"unit": "…", "doc": "…", "least": 0, "most": 100, "default": 0, "fraction": 0}},
//     "channels":  {"pressure": {"unit": "…", "doc": "…", "initial": 0, "from": "…", "resets": false, "rise": "…", "fall": "…"}},
//     "materials": {"wood": {"phase": "solid", "density": 600, "ignition": 570, "fuel": 15, "burnt": "ash", "tags": ["plant"]}},
//     "laws":      [{"transfer": "temperature", "by": "thermal"},
//                   {"name": "burn", "when": "temperature >= ignition && burned < fuel && near.oxygen > 0",
//                    "add": {"burned": "burn_rate", "temperature": "heat"}, "flag": "burning"},
//                   {"when": "phase == liquid && temperature >= boiling", "become": "boiled", "event": "boil"}]
//   }}
//
// on the standard columns and channels. Every problem is said by its pointer and placed in the text.
module meng.matter.json;

import std;
import mlibs.xdef;
import mlibs.error;
import mlibs.json.reader;
import meng.matter;
import :standard_snapshot;
import :convection_snapshot;

namespace meng::matter {
namespace {

using mlibs::json::Document;
using mlibs::json::Node;
using mlibs::json::Problem;

struct Reading : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;

    [[nodiscard]] std::string word(const Node& at, std::string_view what) { return text(at, what).value_or(""); }
    [[nodiscard]] std::optional<std::uint32_t> count(const Node& at, std::string_view what) {
        const auto value = whole(at, what, {0, std::numeric_limits<std::uint32_t>::max()});
        return value ? std::optional(static_cast<std::uint32_t>(*value)) : std::nullopt;
    }
    // What a law changes, and by how much: a sum as text, or a whole number.
    [[nodiscard]] std::vector<Effect> effects(const Node& at, std::string_view what) {
        std::vector<Effect> out;
        for (const auto& [target, amount] : members(at, what, "add: { wetness: 1 }")) {
            if (const auto value = amount.text()) out.push_back({target, *value});
            else if (const auto number = amount.integer(); number && *number >= 0) out.push_back({target, std::to_string(*number)});
            else say(amount, std::format("the amount `{}` changes by is a sum as text (\"wetness * 40\") or a whole number", target));
        }
        return out;
    }
};

[[nodiscard]] Node node_at(Node from, std::string_view pointer) {
    Node at = from;
    while (!pointer.empty() && pointer.front() == '/') {
        pointer.remove_prefix(1);
        const std::size_t end = pointer.find('/');
        std::string token(pointer.substr(0, end));
        pointer = end == std::string_view::npos ? std::string_view{} : pointer.substr(end);
        for (std::size_t tilde = token.find('~'); tilde != std::string::npos; tilde = token.find('~', tilde + 1))
            if (tilde + 1 < token.size()) token.replace(tilde, 2, token[tilde + 1] == '1' ? "/" : "~");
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
    Definition definition;
};

[[nodiscard]] std::expected<Parsed, std::vector<Problem>> parse(std::string_view text, std::string_view file, bool pack = false) {
    auto document = Document::parse(text, std::string(file));
    if (!document) return std::unexpected(std::vector<Problem>{document.error()});
    Reading reader(*document);
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(document->root()["$format"].text(), "matter", 1)) {
        reader.say(document->root()["$format"] ? document->root()["$format"] : document->root(), *wrong);
        return std::unexpected(std::move(reader.problems));
    }
    const Node root = document->root()["matter"];
    if (!root || !root.is_object()) {
        reader.say(document->root(), "a matter definition is {\"matter\": {materials, laws …}}: what `defineMatter` evaluates to");
        return std::unexpected(std::move(reader.problems));
    }
    reader.object(root, {"columns", "channels", "materials", "laws"}, "a matter definition");
    // A pack says only what it adds; a definition starts from the standard columns and channels.
    Definition definition = pack ? Definition{} : Definition::standard();

    for (const auto& [name, node] : reader.members(root["columns"], "`columns`", "columns: { <name>: { … } }")) {
            if (!reader.object(node, {"kind", "unit", "doc", "least", "most", "default", "fraction", "extensive"}, std::format("column `{}`", name))) continue;
            Column column{.name = name};
            if (const auto kind = reader.choice(node["kind"], {"number", "phase", "material"}, "a kind of column")) column.kind = static_cast<ColumnKind>(*kind);
            column.unit = reader.word(node["unit"], "`unit`");
            column.doc = reader.word(node["doc"], "`doc`");
            if (column.kind == ColumnKind::material) {
                column.initial = static_cast<double>(none);
            } else if (column.kind == ColumnKind::phase) {
                reader.say(node, "a definition has one phase column, the standard `phase`");
            } else {
                column.least = reader.number(node["least"], "`least`").value_or(0);
                column.most = reader.number(node["most"], "`most`").value_or(4294967295.0);
                column.initial = reader.number(node["default"], "`default`").value_or(column.least);
                column.fraction = reader.count(node["fraction"], "`fraction`").value_or(0);
                if (const auto value = reader.boolean(node["extensive"], "`extensive`")) column.extensive = *value;
            }
            definition.columns.push_back(std::move(column));
    }
    for (const auto& [name, node] : reader.members(root["channels"], "`channels`", "channels: { <name>: { … } }")) {
        if (!reader.object(node, {"unit", "doc", "initial", "fraction", "from", "resets", "rise", "fall"}, std::format("channel `{}`", name))) continue;
        ChannelSpec channel{.name = name};
        channel.unit = reader.word(node["unit"], "`unit`");
        channel.doc = reader.word(node["doc"], "`doc`");
        channel.initial = reader.number(node["initial"], "`initial`").value_or(0);
        channel.fraction = reader.count(node["fraction"], "`fraction`").value_or(0);
        channel.from = reader.word(node["from"], "`from`");
        if (const auto value = reader.boolean(node["resets"], "`resets`")) channel.resets = *value;
        channel.rise = reader.word(node["rise"], "`rise`");
        channel.fall = reader.word(node["fall"], "`fall`");
        definition.channels.push_back(std::move(channel));
    }
    for (const auto& [name, node] : reader.members(root["materials"], "`materials`", "materials: { <name>: { … } }")) {
        if (!node.is_object()) {
            reader.say(node, std::format("material `{}` is an object: its properties", name));
            continue;
        }
        MaterialSpec material{.name = name};
        for (const auto& [key, value] : node.members()) {
            if (key == "tags") {
                for (const Node& tag : reader.list(value, "`tags`")) {
                    if (const auto word = tag.text()) material.tags.push_back(*word);
                    else reader.say(tag, "a tag is a word");
                }
            } else if (const auto number = value.number()) {
                material.properties.push_back({key, *number});
            } else if (const auto word = value.text()) {
                material.properties.push_back({key, *word});
            } else {
                reader.say(value, std::format("`{}` of `{}` is a number, or the name of a phase or a material", key, name));
            }
        }
        definition.materials.push_back(std::move(material));
    }
    for (const Node& node : reader.list(root["laws"], "`laws`")) {
        if (!node.is_object()) {
            reader.say(node, "a law is an object");
            definition.laws.emplace_back();  // keeps the laws' places
            continue;
        }
        reader.object(node, {"name", "when", "transfer", "by", "multiply", "shift", "add", "take", "set", "raise", "lower", "flag", "become", "event", "recipe", "move"}, "a law");
        LawSpec law;
        law.name = reader.word(node["name"], "`name`");
        law.when = reader.word(node["when"], "`when`");
        law.transfer = reader.word(node["transfer"], "`transfer`");
        law.by = reader.word(node["by"], "`by`");
        law.multiply = reader.count(node["multiply"], "`multiply`").value_or(1);
        law.shift = reader.count(node["shift"], "`shift`").value_or(6);
        law.add = reader.effects(node["add"], "`add`");
        law.take = reader.effects(node["take"], "`take`");
        law.set = reader.effects(node["set"], "`set`");
        law.raise = reader.effects(node["raise"], "`raise`");
        law.lower = reader.effects(node["lower"], "`lower`");
        law.flag = reader.word(node["flag"], "`flag`");
        law.become = reader.word(node["become"], "`become`");
        law.event = reader.word(node["event"], "`event`");
        if (const auto value = reader.boolean(node["recipe"], "`recipe`")) law.recipe = *value;
        if (const Node move = node["move"]; reader.object(move, {"down", "up", "by", "from", "speed", "force", "toward", "accel"}, "a motion")) {
            law.move.said = true;
            law.move.down = reader.word(move["down"], "`down`");
            law.move.up = reader.word(move["up"], "`up`");
            law.move.by = reader.word(move["by"], "`by`");
            law.move.from = reader.number(move["from"], "`from`").value_or(0);
            law.move.speed = reader.number(move["speed"], "`speed`").value_or(0);
            law.move.force = reader.number(move["force"], "`force`").value_or(0);
            law.move.accel = reader.number(move["accel"], "`accel`").value_or(0);
            if (const Node toward = move["toward"]) {
                const std::vector<Node> parts = toward.is_array() ? toward.items() : std::vector<Node>{};
                if (parts.size() != 2) reader.say(toward, "`toward` is a direction: [x, y]");
                else {
                    law.move.toward = true;
                    law.move.toward_x = reader.number(parts[0], "`toward`'s x").value_or(0);
                    law.move.toward_y = reader.number(parts[1], "`toward`'s y").value_or(0);
                }
            }
        }
        definition.laws.push_back(std::move(law));
    }
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return Parsed{std::move(*document), std::move(definition)};
}

}  // namespace

std::expected<Definition, std::vector<mlibs::json::Problem>> read(std::string_view text, std::string_view file) {
    auto parsed = parse(text, file);
    if (!parsed) return std::unexpected(std::move(parsed.error()));
    return std::move(parsed->definition);
}

std::expected<Program, std::vector<mlibs::json::Problem>> prepare_document(std::string_view text, std::string_view file, Limits limits) {
    auto parsed = parse(text, file);
    if (!parsed) return std::unexpected(std::move(parsed.error()));
    auto program = Program::prepare(parsed->definition, limits);
    if (program) return std::move(*program);
    // Said where it is written: the pointer's node, or the nearest thing above it the text has.
    const Failure& failure = program.error();
    const Node at = node_at(parsed->document.root()["matter"], failure.where);
    Problem problem = parsed->document.problem(at, failure.message);
    problem.at = "/matter" + failure.where;
    return std::unexpected(std::vector<Problem>{std::move(problem)});
}

std::expected<Definition, std::vector<mlibs::json::Problem>> read_pack(std::string_view text, std::string_view file) {
    auto parsed = parse(text, file, true);
    if (!parsed) return std::unexpected(std::move(parsed.error()));
    return std::move(parsed->definition);
}

std::expected<Program, std::string> standard_with(std::span<const Definition> packs, Limits limits) {
    auto definition = read(standard_snapshot, "standard.matter.xdef.json");
    if (!definition) return std::unexpected(std::string("the standard definition was refused"));
    for (const Definition& pack : packs) {
        auto laid = overlay(std::move(*definition), pack);
        if (!laid) return std::unexpected(said(laid.error()));
        *definition = std::move(*laid);
    }
    auto program = Program::prepare(*definition, limits);
    if (!program) return std::unexpected(std::format("{} at {}", program.error().message, program.error().where));
    return std::move(*program);
}

std::expected<Program, std::vector<mlibs::json::Problem>> standard() { return prepare_document(standard_snapshot, "standard.matter.xdef.json"); }
std::expected<Definition, std::vector<mlibs::json::Problem>> convection() { return read_pack(convection_snapshot, "convection.matter.xdef.json"); }

}  // namespace meng::matter
