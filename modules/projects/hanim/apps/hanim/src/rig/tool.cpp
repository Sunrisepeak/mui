// hanim.rig.tool: the subject `rig` — what the `hanim` command runs beside `document`, `timeline` and `machine`.
module hanim.rig.tool;

import std;
import openas;
import hanim.skeleton.rig;
import hanim.studio;
import mlibs.json;
import mlibs.hash;
import mlibs.image;
import mlibs.math;
import mrender.vector;
import mrender.raster;
import mcpplibs.os;
import nlohmann.json;

namespace hanim::rig::tool {

namespace {

namespace os = mcpplibs::os;
namespace agent = meng::agent;
namespace edit = hanim::studio::edit;
namespace flat = hanim::skeleton::flat;
namespace det = mlibs::math::det;
using Json = nlohmann::json;
using agent::Answer;
using agent::DesignNode;
using agent::DesignProperty;
using agent::Request;
using agent::ValueType;
using mlibs::json::Node;

constexpr std::string_view suffix = ".rig.xdef.json";
constexpr double to_degrees = 180.0 / 3.14159265358979323846;

void wrong(Answer& answer, std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); }

std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.filename().u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}
std::string stem_of(std::string_view name) { return std::string(name.substr(0, name.size() - suffix.size())); }
double rounded(double value) { return std::round(value * 1000.0) / 1000.0; }

struct Opened {
    std::string text;
    skeleton::rig::Document rig;
};
std::expected<Opened, std::string> open(const std::filesystem::path& path) {
    auto text = os::fs::read(path);
    if (!text) return std::unexpected(std::format("cannot read {}: {}", utf8(path), text.error().message()));
    auto read_rig = skeleton::rig::read(*text, utf8(path));
    if (!read_rig) return std::unexpected(read_rig.error().text());
    return Opened{std::string(std::move(*text)), std::move(*read_rig)};
}

// ── the pose ──

// The pose at a clip's moment (none: the setup pose, its constraints applied).
std::expected<flat::Pose, std::string> pose_of(const skeleton::rig::Document& rig, std::optional<std::string_view> clip, double time) {
    flat::Pose pose(rig.rig);
    if (!clip) {
        pose.update(rig.rig);
        return pose;
    }
    const flat::Clip* found = rig.clip(*clip);
    if (!found) {
        std::string names;
        for (const flat::Clip& one : rig.clips) names += std::format("{}`{}`", names.empty() ? "" : ", ", one.name);
        return std::unexpected(std::format("the rig has no clip `{}`{}", *clip, names.empty() ? std::string(" (it has none)") : std::format(" (it has {})", names)));
    }
    found->sample(rig.rig, time, pose);
    return pose;
}

std::size_t skin_of(const skeleton::rig::Document& rig, std::optional<std::string_view> skin, std::string& problem) {
    if (!skin) return 0;
    const auto& skins = rig.rig.definition().skins;
    const auto found = std::ranges::find(skins, *skin, &flat::Skin::name);
    if (found == skins.end()) problem = std::format("the rig has no skin `{}`", *skin);
    return static_cast<std::size_t>(found - skins.begin());
}

Json pair_of(flat::Vec2 value) { return Json::array({rounded(value.x), rounded(value.y)}); }

// What the pose holds, for an agent: bones in the world, the IKs' reach, slots, what is drawn.
Json posed(const skeleton::rig::Document& rig, const flat::Pose& pose, std::size_t skin) {
    const flat::Definition& definition = rig.rig.definition();
    Json bones = Json::array();
    for (std::size_t index = 0; index < definition.bones.size(); ++index) {
        const flat::Affine& world = pose.worlds()[index];
        const flat::Vec2 tip = world.apply({definition.bones[index].length, 0});
        bones.push_back({{"name", definition.bones[index].name},
                         {"at", pair_of({world.x, world.y})},
                         {"tip", pair_of(tip)},
                         {"turn", rounded(det::atan2(world.c, world.a) * to_degrees)},
                         {"scale", Json::array({rounded(std::sqrt(static_cast<double>(world.a) * world.a + static_cast<double>(world.c) * world.c)),
                                                rounded(std::sqrt(static_cast<double>(world.b) * world.b + static_cast<double>(world.d) * world.d))})}});
    }
    Json reach = Json::array();
    for (std::size_t index = 0; index < definition.ik.size(); ++index) {
        const flat::Ik& ik = definition.ik[index];
        const std::uint32_t last = ik.bones.back();
        const flat::Vec2 tip = pose.worlds()[last].apply({definition.bones[last].length, 0});
        const flat::Affine& target = pose.worlds()[ik.target];
        const double apart = std::hypot(static_cast<double>(tip.x) - target.x, static_cast<double>(tip.y) - target.y);
        reach.push_back({{"name", ik.name}, {"mix", rounded(pose.ik_mix()[index])}, {"apart", rounded(apart)}});
    }
    Json slots = Json::array();
    for (std::size_t index = 0; index < definition.slots.size(); ++index) {
        const flat::Colour colour = pose.colour(static_cast<std::uint32_t>(index));
        slots.push_back({{"name", definition.slots[index].name},
                         {"attachment", pose.attachment(static_cast<std::uint32_t>(index))},
                         {"colour", Json::array({rounded(colour.r), rounded(colour.g), rounded(colour.b), rounded(colour.a)})}});
    }
    Json drawn = Json::array();
    for (const flat::Draw& item : flat::drawn(rig.rig, pose, skin)) {
        float left = std::numeric_limits<float>::max(), bottom = left, right = std::numeric_limits<float>::lowest(), top = right;
        for (const flat::Vec2& at : item.positions) {
            left = std::min(left, at.x), right = std::max(right, at.x);
            bottom = std::min(bottom, at.y), top = std::max(top, at.y);
        }
        Json one{{"slot", definition.slots[item.slot].name},
                 {"kind", item.kind == flat::Draw::Kind::mask ? "mask" : "picture"},
                 {"bounds", Json::array({rounded(left), rounded(bottom), rounded(right), rounded(top)})}};
        if (item.kind == flat::Draw::Kind::mask) one["inverted"] = item.inverted;
        else one["path"] = item.path;
        if (item.closes > 0) one["ends_mask"] = true;
        drawn.push_back(std::move(one));
    }
    return Json{{"bones", std::move(bones)}, {"ik", std::move(reach)}, {"slots", std::move(slots)}, {"drawn", std::move(drawn)}};
}

void check(Answer& answer, const std::filesystem::path& path) {
    auto opened = open(path);
    if (!opened) return wrong(answer, opened.error());
    const flat::Definition& definition = opened->rig.rig.definition();
    // The bones as a tree: each with its children.
    const std::function<Json(std::int32_t)> below = [&](std::int32_t parent) {
        Json out = Json::array();
        for (std::size_t index = 0; index < definition.bones.size(); ++index)
            if (definition.bones[index].parent == parent) {
                Json one{{"name", definition.bones[index].name}, {"length", rounded(definition.bones[index].length)}};
                if (Json children = below(static_cast<std::int32_t>(index)); !children.empty()) one["bones"] = std::move(children);
                out.push_back(std::move(one));
            }
        return out;
    };
    Json slots = Json::array();
    for (const flat::Slot& slot : definition.slots)
        slots.push_back({{"name", slot.name}, {"bone", definition.bones[slot.bone].name}, {"attachment", slot.attachment}});
    Json skins = Json::array();
    for (const flat::Skin& skin : definition.skins) {
        Json attachments = Json::array();
        for (const flat::Skin::Entry& entry : skin.entries)
            attachments.push_back({{"slot", definition.slots[entry.slot].name},
                                   {"name", entry.name},
                                   {"kind", std::holds_alternative<flat::Mask>(entry.attachment) ? "mask" : std::holds_alternative<flat::Mesh>(entry.attachment) ? "mesh" : "region"}});
        skins.push_back({{"name", skin.name}, {"attachments", std::move(attachments)}});
    }
    const auto names = [](const auto& list) {
        Json out = Json::array();
        for (const auto& item : list) out.push_back(item.name);
        return out;
    };
    Json clips = Json::array();
    for (const flat::Clip& clip : opened->rig.clips)
        clips.push_back({{"name", clip.name}, {"duration", rounded(clip.duration)}, {"tracks", clip.bones.size() + clip.slots.size() + clip.deforms.size() + clip.iks.size()}});
    answer.data(Json{{"ok", true},
                     {"bones", below(-1)},
                     {"slots", std::move(slots)},
                     {"skins", std::move(skins)},
                     {"ik", names(definition.ik)},
                     {"transforms", names(definition.transforms)},
                     {"paths", names(definition.paths)},
                     {"clips", std::move(clips)},
                     {"pictures", opened->rig.pictures}}
                    .dump());
    answer.result();
}

void at(Answer& answer, const std::filesystem::path& path, const Request& request) {
    auto opened = open(path);
    if (!opened) return wrong(answer, opened.error());
    const auto clip = request["clip"].text();
    const double time = request["time"].number().value_or(0);
    if (!std::isfinite(time) || time < 0) return wrong(answer, "`time` is seconds into the clip, zero or more");
    std::string problem;
    const std::size_t skin = skin_of(opened->rig, request["skin"].text(), problem);
    if (!problem.empty()) return wrong(answer, problem);
    auto pose = pose_of(opened->rig, clip, time);
    if (!pose) return wrong(answer, pose.error());
    Json out = posed(opened->rig, *pose, skin);
    out["time"] = time;
    if (clip) out["clip"] = *clip;
    answer.data(out.dump());
    answer.result();
}

// ── the design's addresses ──

struct Address {
    std::string stem;
    std::vector<std::string> inside;  // "bones", "upper"; "clips", "wave", "bones", "0"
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
std::optional<std::size_t> number_of(std::string_view word) {
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (word.empty() || error != std::errc{} || end != word.data() + word.size()) return std::nullopt;
    return value;
}

constexpr std::array<std::string_view, 7> sections{"bones", "slots", "skins", "ik", "transforms", "paths", "clips"};
constexpr std::array<std::string_view, 4> track_lists{"bones", "slots", "deforms", "ik"};
std::string_view item_kind(std::string_view section) {
    if (section == "bones") return "bone";
    if (section == "slots") return "slot";
    if (section == "skins") return "skin";
    if (section == "ik") return "ik_constraint";
    if (section == "transforms") return "transform";
    if (section == "paths") return "path";
    return "clip";
}

struct Located {
    std::string pointer;  // "/rig", "/rig/bones/2", "/rig/clips/0/bones/1"
    std::string kind;     // rig, a section's name, an item's kind, attachment, track
    std::string list;     // a track's list (bones, slots, deforms, ik)
};
std::expected<Located, std::string> locate(const Node& root, const std::string& stem, std::span<const std::string> inside) {
    if (inside.empty()) return Located{"/rig", "rig", {}};
    const std::string& section = inside.front();
    if (!std::ranges::contains(sections, section)) return std::unexpected(std::format("`{}` is no part of a rig (bones, slots, skins, ik, transforms, paths, clips)", section));
    std::string pointer = "/rig/" + section;
    if (inside.size() == 1) return Located{pointer, section, {}};
    const auto items = root.at(pointer).items();
    const auto found = std::ranges::find_if(items, [&](const Node& item) { return item["name"].text() == inside[1]; });
    if (found == items.end()) return std::unexpected(std::format("`{}` has no {} `{}`", stem, item_kind(section), inside[1]));
    pointer += std::format("/{}", found - items.begin());
    if (inside.size() == 2) return Located{pointer, std::string(item_kind(section)), {}};
    if (section == "skins" && inside.size() == 3) {
        const auto index = number_of(inside[2]);
        if (!index || *index >= (*found)["attachments"].size()) return std::unexpected(std::format("skin `{}` has no attachment `{}` (by its index)", inside[1], inside[2]));
        return Located{std::format("{}/attachments/{}", pointer, *index), "attachment", {}};
    }
    if (section == "clips" && inside.size() == 4 && std::ranges::contains(track_lists, inside[2])) {
        const auto index = number_of(inside[3]);
        if (!index || *index >= (*found)[inside[2]].size()) return std::unexpected(std::format("clip `{}` has no {} track `{}` (by its index)", inside[1], inside[2], inside[3]));
        return Located{std::format("{}/{}/{}", pointer, inside[2], *index), "track", inside[2]};
    }
    return std::unexpected(std::format("`{}` has no node `{}` there", stem, inside.back()));
}

// What goes inside a node: the array its items are in (none: nothing goes in).
std::optional<std::string> inside_of(const Located& located) {
    if (std::ranges::contains(sections, located.kind)) return located.pointer;
    if (located.kind == "skin") return located.pointer + "/attachments";
    if (located.kind == "track" && located.list != "slots") return located.pointer + "/keys";
    return std::nullopt;
}

std::string set_request(std::string_view node, std::string_view property) {
    return std::format(R"({{"op":"rig.set","node":{},"property":{},"value":{{"$value":{{}}}}}})", agent::json_text(node), agent::json_text(property));
}
DesignProperty property_of(std::string_view node, std::string_view name, ValueType type, const Node& value, bool optional = false, std::string values = {}) {
    DesignProperty out{.name = std::string(name), .type = type, .value = value ? value.dump() : std::string("null"), .values = std::move(values)};
    out.optional = optional;
    if (type == ValueType::duration) out.unit = "s", out.minimum = 0.0;
    out.write = set_request(node, name);
    return out;
}
DesignProperty ranged(DesignProperty property, std::optional<double> minimum, std::optional<double> maximum, std::string unit = {}) {
    property.minimum = minimum;
    property.maximum = maximum;
    if (!unit.empty()) property.unit = std::move(unit);
    return property;
}

std::string attachment_kind(const Node& entry) {
    for (const std::string_view kind : {"region", "mesh", "mask"})
        if (entry[kind]) return std::string(kind);
    return "?";
}
std::string track_label(const Node& track, std::string_view list) {
    if (list == "bones") return std::format("{} {}", track["bone"].text().value_or("?"), track["channel"].text().value_or("?"));
    if (list == "slots") {
        std::string what = track["colour"] ? "colour" : "";
        if (track["attachment"]) what += std::string(what.empty() ? "" : ", ") + "attachment";
        return std::format("{} {}", track["slot"].text().value_or("?"), what);
    }
    if (list == "deforms") return std::format("{} ▸ {} deform", track["slot"].text().value_or("?"), track["attachment"].text().value_or("?"));
    return std::format("{} mix", track["ik"].text().value_or("?"));
}
// The times a track's keys are at (a slot track's two lists together).
std::vector<double> key_times(const Node& track) {
    std::vector<double> out;
    for (const std::string_view list : {"keys", "attachment", "colour"})
        for (const Node& key : track[list].items()) out.push_back(key["time"].number().value_or(0));
    std::ranges::sort(out);
    return out;
}

std::string names_in(const Node& list) {
    std::string out;
    for (const Node& item : list.items())
        if (const auto name = item["name"].text()) out += (out.empty() ? "" : " ") + *name;
    return out;
}

// ── the picture ──

struct Frame {
    float left = 0, bottom = 0, right = 0, top = 0;
};
void grow(Frame& frame, bool& any, std::span<const flat::Draw> items, const flat::Pose& pose) {
    const auto take = [&](flat::Vec2 at) {
        if (!any) frame = {at.x, at.y, at.x, at.y}, any = true;
        frame.left = std::min(frame.left, at.x), frame.right = std::max(frame.right, at.x);
        frame.bottom = std::min(frame.bottom, at.y), frame.top = std::max(frame.top, at.y);
    };
    for (const flat::Draw& item : items)
        for (const flat::Vec2& at : item.positions) take(at);
    for (const flat::Affine& world : pose.worlds()) take({world.x, world.y});
}

}  // namespace

// ── the subject ──

// `rig.paint`: a bone's weight brushed on a mesh attachment's vertices at the setup pose (flat::painted), written as one
// `rig.set` of the mesh's vertices, so it is one change of the rig's history and its undo the vertices before.
namespace {
void paint(const std::filesystem::path& directory_, const edit::JsonSubject& rigs, const Request& request, Answer& answer) {
    const auto node = request["node"].text();
    const auto bone_name = request["bone"].text();
    const auto at = request["at"].items();
    if (!node || !bone_name || at.size() != 2 || !at[0].number() || !at[1].number())
        return wrong(answer, "`rig.paint` names the mesh attachment (`node`, as `tree` gives it), the `bone` and where the brush is (`at`: [x, y] in the world at setup)");
    if (directory_.empty()) return wrong(answer, "`rig.paint` paints a designed subject's attachment: serve a directory of rigs");
    const Address split_address = split(*node);
    const std::string file = split_address.stem + std::string(suffix);
    auto text = os::fs::read(directory_ / os::fs::from_utf8(file));
    if (!text) return answer.fail(openas::error_code::not_found, std::format("no rig `{}` here (ask `tree`)", split_address.stem));
    auto parsed = mlibs::json::Document::parse(*text, file);
    if (!parsed) return answer.fail(openas::error_code::failed, parsed.error().text());
    const auto located = locate(parsed->root(), split_address.stem, split_address.inside);
    if (!located) return answer.fail(openas::error_code::not_found, located.error());
    if (located->kind != "attachment") return wrong(answer, std::format("`{}` is no attachment: paint a skin's mesh (`<rig>/skins/<skin>/<index>`)", *node));
    // Which skin and attachment the pointer names: /rig/skins/S/attachments/A.
    std::size_t skin = 0, entry = 0;
    if (std::sscanf(located->pointer.c_str(), "/rig/skins/%zu/attachments/%zu", &skin, &entry) != 2) return wrong(answer, "the attachment's place could not be read");
    auto document = skeleton::rig::read(*text, file);
    if (!document) return answer.fail(openas::error_code::failed, document.error().text());
    const flat::Definition& definition = document->rig.definition();
    if (skin >= definition.skins.size() || entry >= definition.skins[skin].entries.size()) return answer.fail(openas::error_code::not_found, "the attachment is not in the rig as read");
    const auto* mesh = std::get_if<flat::Mesh>(&definition.skins[skin].entries[entry].attachment);
    if (!mesh) return wrong(answer, std::format("`{}` is no mesh: weights are a mesh's", *node));
    const auto bone = document->rig.bone(*bone_name);
    if (!bone) return wrong(answer, std::format("the rig has no bone `{}`", *bone_name));
    // The bind pose: the setup without its IK, where a mesh's vertices are bound.
    flat::Pose pose(document->rig);
    for (float& mix : pose.ik_mix()) mix = 0;
    pose.update(document->rig);
    const flat::Brush brush{.bone = *bone,
                            .centre = {static_cast<float>(*at[0].number()), static_cast<float>(*at[1].number())},
                            .radius = static_cast<float>(request["radius"].number().value_or(10)),
                            .strength = static_cast<float>(request["strength"].number().value_or(0.5)),
                            .erase = request["erase"].boolean().value_or(false)};
    auto vertices = flat::painted(pose, mesh->vertices, brush);
    if (!vertices) return wrong(answer, vertices.error().text);
    // The vertices as the rig writes them: one bone, its place; several, each with its weight.
    const auto number = [](float value) {
        const std::string out = std::format("{}", value);
        return out == "-0" ? std::string("0") : out;
    };
    const auto influence = [&](const flat::Influence& one, bool weighted) {
        return std::format(R"({{"bone":{},"at":[{},{}]{}}})", agent::json_text(definition.bones[one.bone].name), number(one.at.x), number(one.at.y),
                           weighted ? std::format(R"(,"weight":{})", number(one.weight)) : std::string());
    };
    std::string value = "[";
    for (std::size_t index = 0; index < vertices->size(); ++index) {
        const auto& influences = (*vertices)[index].influences;
        std::string one;
        if (influences.size() == 1) {
            one = influence(influences.front(), false);
        } else {
            one = "[";
            for (std::size_t inner = 0; inner < influences.size(); ++inner) one += (inner ? "," : "") + influence(influences[inner], true);
            one += "]";
        }
        value += (index ? "," : "") + one;
    }
    value += "]";
    auto written = agent::parse_request(std::format(R"({{"op":"rig.set","file":{},"pointer":{},"value":{}}})", agent::json_text(file),
                                                    agent::json_text(located->pointer + "/mesh/vertices"), value));
    if (!written) return answer.fail(openas::error_code::failed, written.error());
    written->actor = request.actor;
    edit::change(rigs, "rig.set", *written, answer);
}
}  // namespace

std::filesystem::path Rigs::file_of(std::string_view given) const {
    std::filesystem::path file = os::fs::from_utf8(given);
    if (!directory_.empty() && file.is_relative()) file = directory_ / file;
    return file;
}

void Rigs::operate(std::string_view operation, const Request& request, Answer& answer) {
    if (operation == "rig.set" || operation == "rig.insert" || operation == "rig.remove" || operation == "rig.move" || operation == "rig.paint") {
        const edit::JsonSubject rigs{
            .name = "rig",
            .suffix = suffix,
            .directory = directory_,
            .locate = [](const Node& root, const std::string& stem, std::span<const std::string> inside) -> std::expected<edit::Located, std::string> {
                auto located = locate(root, stem, inside);
                if (!located) return std::unexpected(located.error());
                return edit::Located{.pointer = located->pointer, .inside = inside_of(*located)};
            },
            .refused = [](std::string_view text, std::string_view file) -> std::optional<std::string> {
                if (auto checked = skeleton::rig::read(text, file); !checked) return checked.error().text();
                return std::nullopt;
            }};
        if (operation == "rig.paint") return paint(directory_, rigs, request, answer);
        return edit::change(rigs, operation, request, answer);
    }
    const auto file = request["file"].text();
    if (!file) return wrong(answer, std::format("`{}` names its `file`: a <name>{}", operation, suffix));
    if (operation == "rig.check") return check(answer, file_of(*file));
    if (operation == "rig.at") return tool::at(answer, file_of(*file), request);
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the rig's operations", operation));
}

std::uint64_t Rigs::state_hash() const {
    if (directory_.empty()) return 0;
    mlibs::hash::Fnv1a hash;
    for (const auto& [name, text] : const_cast<Rigs*>(this)->texts()) hash.str(name).str(text);
    return hash.value();
}

std::map<std::string, std::string> Rigs::texts() {
    std::map<std::string, std::string> out;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory_, error)) {
        const std::string name = utf8(entry.path());
        if (!entry.is_regular_file() || !name.ends_with(suffix)) continue;
        if (auto text = os::fs::read(entry.path())) out.emplace(name, std::move(*text));
    }
    return out;
}

std::expected<std::string, std::string> Rigs::apply(const std::map<std::string, std::string>& texts, Reason) {
    // Each read first: nothing is written unless all do.
    for (const auto& [name, text] : texts) {
        if (!name.ends_with(suffix) || name.contains('/') || name.contains('\\')) return std::unexpected(std::format("{} is not a rig of this directory (<name>{})", name, suffix));
        if (auto read_rig = skeleton::rig::read(text, name); !read_rig) return std::unexpected(std::format("{} does not read: {}", name, read_rig.error().text()));
    }
    Json changed = Json::array(), removed = Json::array();
    for (const auto& [name, text] : this->texts())
        if (!texts.contains(name)) {
            std::error_code error;
            std::filesystem::remove(directory_ / os::fs::from_utf8(name), error);
            removed.push_back(name);
        }
    for (const auto& [name, text] : texts) {
        const auto file = directory_ / os::fs::from_utf8(name);
        if (os::fs::read(file).value_or("") == text) continue;
        if (!os::fs::write_atomic(file, text)) return std::unexpected(std::format("{} not written", name));
        changed.push_back(name);
    }
    return Json{{"changed", changed}, {"removed", removed}}.dump();
}

std::string Rigs::state() { return std::format("{:016x}", state_hash()); }

std::optional<agent::Design::Place> Rigs::place_of(const Request& request) const {
    const auto node = request["node"].text();
    if (!node || request.op == "rig.insert") return std::nullopt;
    return Place{.address = *node, .property = request["property"].text().value_or("")};
}

std::expected<std::vector<DesignNode>, std::string> Rigs::children(std::string_view address) {
    std::vector<DesignNode> out;
    if (address.empty()) {
        for (const auto& [name, text] : texts()) {
            auto document = mlibs::json::Document::parse(text, name);
            const std::string stem = stem_of(name);
            std::string label = stem;
            if (!document) label += " (does not read)";
            else label += std::format(" ({} bones, {} clips)", document->root()["rig"]["bones"].size(), document->root()["rig"]["clips"].size());
            out.push_back({.address = stem, .kind = "rig", .label = std::move(label), .children = document ? sections.size() : 0});
        }
        return out;
    }
    const Address split_address = split(address);
    auto text = os::fs::read(directory_ / os::fs::from_utf8(split_address.stem + std::string(suffix)));
    if (!text) return std::unexpected(std::format("no rig `{}` here (ask `tree`)", split_address.stem));
    auto document = mlibs::json::Document::parse(*text, split_address.stem);
    if (!document) return std::unexpected(document.error().text());
    const Node root = document->root();
    const auto located = locate(root, split_address.stem, split_address.inside);
    if (!located) return std::unexpected(located.error());
    const std::string base(address);
    const Node node = root.at(located->pointer);
    if (located->kind == "rig") {
        for (const std::string_view section : sections)
            out.push_back({.address = std::format("{}/{}", base, section), .kind = std::string(section), .label = std::string(section), .children = node[section].size()});
        return out;
    }
    if (std::ranges::contains(sections, located->kind)) {
        for (const Node& item : node.items()) {
            const std::string name = item["name"].text().value_or("?");
            std::string label = name;
            std::size_t inside = 0;
            if (located->kind == "bones" && item["parent"]) label += " ← " + item["parent"].text().value_or("?");
            if (located->kind == "slots") label += std::format(" on {}{}", item["bone"].text().value_or("?"), item["attachment"] ? " ▸ " + item["attachment"].text().value_or("") : std::string());
            if (located->kind == "skins") inside = item["attachments"].size();
            if (located->kind == "clips") {
                for (const std::string_view list : track_lists) inside += item[list].size();
                if (const auto duration = item["duration"].number()) label += std::format(" ({} s)", *duration);
            }
            if (located->kind == "ik") label += " → " + item["target"].text().value_or("?");
            out.push_back({.address = std::format("{}/{}", base, name), .kind = std::string(item_kind(located->kind)), .label = std::move(label), .children = inside});
        }
        return out;
    }
    if (located->kind == "skin") {
        const auto items = node["attachments"].items();
        for (std::size_t index = 0; index < items.size(); ++index)
            out.push_back({.address = std::format("{}/{}", base, index),
                           .kind = "attachment",
                           .label = std::format("{} ▸ {} ({})", items[index]["slot"].text().value_or("?"), items[index]["name"].text().value_or("?"), attachment_kind(items[index])),
                           .children = 0});
        return out;
    }
    if (located->kind == "clip") {
        for (const std::string_view list : track_lists) {
            const auto items = node[list].items();
            for (std::size_t index = 0; index < items.size(); ++index)
                out.push_back({.address = std::format("{}/{}/{}", base, list, index), .kind = "track", .label = track_label(items[index], list), .children = 0});
        }
        return out;
    }
    return out;  // a bone, a slot, an attachment, a constraint, a track: nothing inside
}

std::vector<agent::NodeKind> Rigs::kinds() const {
    const auto insert = [](std::string_view value) {
        return std::format(R"({{"op":"rig.insert","node":{{"$parent":{{}}}},"index":{{"$index":{{}}}},"value":{}}})", value);
    };
    constexpr std::string_view remove = R"({"op":"rig.remove","node":{"$address":{}}})";
    constexpr std::string_view move = R"({"op":"rig.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})";
    const auto item = [&](std::string_view kind, std::string_view summary) {
        return agent::NodeKind{.kind = std::string(kind), .summary = std::string(summary), .remove = std::string(remove), .move = std::string(move)};
    };
    return {
        {.kind = "rig", .summary = "a two-dimensional rig: its bones, slots, skins, constraints and clips"},
        {.kind = "bones", .summary = "a rig's bones, each after its parent", .insert = insert(R"({"name":"bone","parent":"root","length":20})")},
        item("bone", "a bone: its parent, length, place, turn, scale and shear in its parent's space, and what it takes of the parent"),
        {.kind = "slots", .summary = "a rig's slots in draw order (the first drawn first)", .insert = insert(R"({"name":"slot","bone":"root"})")},
        item("slot", "a slot: the bone it is on, the attachment it shows at setup, its colour and blend"),
        {.kind = "skins", .summary = "a rig's skins, the first the default", .insert = insert(R"({"name":"skin","attachments":[]})")},
        {.kind = "skin", .summary = "a skin: the attachments it gives slots by name", .insert = insert(R"({"slot":"slot","name":"region","region":{"width":10,"height":10}})"),
         .remove = std::string(remove), .move = std::string(move)},
        item("attachment", "an attachment: a region (a picture's quad on a bone), a mesh (a picture on weighted vertices) or a mask (an outline cutting the slots after it)"),
        {.kind = "ik", .summary = "a rig's IK constraints", .insert = insert(R"({"name":"ik","bones":["bone"],"target":"root"})")},
        item("ik_constraint", "an IK constraint: one, two or a chain of bones turned so the last one's tip reaches the target"),
        {.kind = "transforms", .summary = "a rig's transform constraints", .insert = insert(R"({"name":"transform","bones":["bone"],"target":"root"})")},
        item("transform", "a transform constraint: bones follow a target's world turn, place and scale by their mixes"),
        {.kind = "paths", .summary = "a rig's path constraints", .insert = insert(R"({"name":"path","bones":["bone"],"bone":"root","points":[[0,0],[10,0]]})")},
        item("path", "a path constraint: bones laid along a path in a bone's space"),
        {.kind = "clips", .summary = "a rig's clips", .insert = insert(R"({"name":"clip","duration":1})")},
        {.kind = "clip", .summary = "a clip: tracks of keys for bones, slots, deformations and IKs over its duration", .remove = std::string(remove), .move = std::string(move)},
        {.kind = "track", .summary = "a track: one bone's channel, a slot's attachment and colour, a mesh's deformation or an IK's mix, keyed in time order",
         .insert = insert(R"({"time":0,"value":[0,0]})"), .remove = std::string(remove), .move = std::string(move)},
    };
}

std::expected<std::vector<DesignProperty>, std::string> Rigs::properties(std::string_view address) {
    const Address split_address = split(address);
    auto text = os::fs::read(directory_ / os::fs::from_utf8(split_address.stem + std::string(suffix)));
    if (!text) return std::unexpected(std::format("no rig `{}` here (ask `tree`)", split_address.stem));
    auto document = mlibs::json::Document::parse(*text, split_address.stem);
    if (!document) return std::unexpected(document.error().text());
    const Node root = document->root();
    const auto located = locate(root, split_address.stem, split_address.inside);
    if (!located) return std::unexpected(located.error());
    const Node node = root.at(located->pointer);
    const Node rig = root["rig"];
    std::vector<DesignProperty> out;
    const auto add = [&](std::string_view name, ValueType type, bool optional = true, std::string values = {}) {
        out.push_back(property_of(address, name, type, node.at(std::format("/{}", name)), optional, std::move(values)));
    };
    const std::string kind = located->kind;
    if (kind == "bone") {
        add("name", ValueType::text, false);
        add("parent", ValueType::reference, true, "bone");
        out.push_back(ranged(property_of(address, "length", ValueType::number, node["length"], true), 0.0, std::nullopt));
        add("x", ValueType::number);
        add("y", ValueType::number);
        out.push_back(ranged(property_of(address, "rotation", ValueType::number, node["rotation"], true), std::nullopt, std::nullopt, "deg"));
        add("scale", ValueType::vector);
        add("shear", ValueType::vector);
        add("inherit", ValueType::choice, true, "normal only_translation no_rotation_or_reflection no_scale no_scale_or_reflection");
        add("at", ValueType::vector);
        add("doc", ValueType::text);
    } else if (kind == "slot") {
        add("name", ValueType::text, false);
        add("bone", ValueType::reference, false, "bone");
        // The attachments some skin gives this slot.
        std::string offered;
        for (const Node& skin : rig["skins"].items())
            for (const Node& entry : skin["attachments"].items())
                if (entry["slot"].text() == node["name"].text())
                    if (const auto name = entry["name"].text(); name && !(" " + offered + " ").contains(" " + *name + " ")) offered += (offered.empty() ? "" : " ") + *name;
        add("attachment", ValueType::choice, true, offered);
        add("colour", ValueType::vector);
        add("blend", ValueType::choice, true, "normal additive multiply screen");
        add("at", ValueType::vector);
        add("doc", ValueType::text);
    } else if (kind == "skin") {
        add("name", ValueType::text, false);
        add("doc", ValueType::text);
    } else if (kind == "attachment") {
        add("slot", ValueType::reference, false, "slot");
        add("name", ValueType::text, false);
        const std::string form = attachment_kind(node);
        if (form == "region") {
            add("region/path", ValueType::text);
            add("region/x", ValueType::number);
            add("region/y", ValueType::number);
            out.push_back(ranged(property_of(address, "region/rotation", ValueType::number, node["region"]["rotation"], true), std::nullopt, std::nullopt, "deg"));
            add("region/scale", ValueType::vector);
            out.push_back(ranged(property_of(address, "region/width", ValueType::number, node["region"]["width"], false), 0.0, std::nullopt, "px"));
            out.push_back(ranged(property_of(address, "region/height", ValueType::number, node["region"]["height"], false), 0.0, std::nullopt, "px"));
            add("region/colour", ValueType::vector);
        } else if (form == "mesh") {
            add("mesh/path", ValueType::text);
            add("mesh/colour", ValueType::vector);
            add("mesh/vertices", ValueType::json, false);
            add("mesh/uvs", ValueType::json, false);
            add("mesh/triangles", ValueType::json, false);
        } else if (form == "mask") {
            add("mask/until", ValueType::reference, true, "slot");
            add("mask/inverted", ValueType::boolean);
            add("mask/vertices", ValueType::json, false);
        }
    } else if (kind == "ik_constraint") {
        add("name", ValueType::text, false);
        add("bones", ValueType::list, false, "reference");
        add("target", ValueType::reference, false, "bone");
        out.push_back(ranged(property_of(address, "mix", ValueType::number, node["mix"], true), 0.0, 1.0));
        out.push_back(ranged(property_of(address, "bend", ValueType::integer, node["bend"], true), -1.0, 1.0));
        add("stretch", ValueType::boolean);
        add("compress", ValueType::boolean);
        add("order", ValueType::integer);
        add("doc", ValueType::text);
    } else if (kind == "transform") {
        add("name", ValueType::text, false);
        add("bones", ValueType::list, false, "reference");
        add("target", ValueType::reference, false, "bone");
        for (const std::string_view mix : {"mix_rotate", "mix_x", "mix_y", "mix_scale_x", "mix_scale_y"})
            out.push_back(ranged(property_of(address, mix, ValueType::number, node[mix], true), 0.0, 1.0));
        out.push_back(ranged(property_of(address, "offset_rotation", ValueType::number, node["offset_rotation"], true), std::nullopt, std::nullopt, "deg"));
        add("offset", ValueType::vector);
        add("offset_scale", ValueType::vector);
        add("order", ValueType::integer);
        add("doc", ValueType::text);
    } else if (kind == "path") {
        add("name", ValueType::text, false);
        add("bones", ValueType::list, false, "reference");
        add("bone", ValueType::reference, false, "bone");
        add("points", ValueType::json, false);
        add("curve", ValueType::boolean);
        add("position", ValueType::number);
        add("spacing", ValueType::number);
        for (const std::string_view mix : {"mix_rotate", "mix_x", "mix_y"}) out.push_back(ranged(property_of(address, mix, ValueType::number, node[mix], true), 0.0, 1.0));
        out.push_back(ranged(property_of(address, "offset_rotation", ValueType::number, node["offset_rotation"], true), std::nullopt, std::nullopt, "deg"));
        add("order", ValueType::integer);
        add("doc", ValueType::text);
    } else if (kind == "clip") {
        add("name", ValueType::text, false);
        add("duration", ValueType::duration);
        add("at", ValueType::vector);
        add("doc", ValueType::text);
    } else if (kind == "track") {
        if (located->list == "bones") {
            add("bone", ValueType::reference, false, "bone");
            add("channel", ValueType::choice, false, "translate scale shear rotate");
            add("keys", ValueType::json, false);
        } else if (located->list == "slots") {
            add("slot", ValueType::reference, false, "slot");
            add("attachment", ValueType::json);
            add("colour", ValueType::json);
        } else if (located->list == "deforms") {
            add("slot", ValueType::reference, false, "slot");
            add("attachment", ValueType::text, false);
            add("keys", ValueType::json, false);
        } else {
            add("ik", ValueType::choice, false, names_in(rig["ik"]));
            add("keys", ValueType::json, false);
        }
    }
    return out;  // the rig, a section: its items are its nodes
}

std::expected<agent::DesignTime, std::string> Rigs::time(std::string_view at) {
    if (at.empty()) return std::unexpected(std::string("a directory's rigs each have their clips' time: `at` names a rig or a clip (ask `tree`)"));
    const Address split_address = split(at);
    auto opened = open(directory_ / os::fs::from_utf8(split_address.stem + std::string(suffix)));
    if (!opened) return std::unexpected(opened.error());
    auto document = mlibs::json::Document::parse(opened->text, split_address.stem);
    const Node clips = document->root()["rig"]["clips"];
    // A rig: its clips side by side, each its span.
    if (split_address.inside.size() < 2 || split_address.inside[0] != "clips") {
        agent::DesignTime out{.duration = 0, .rate = 60, .markers = {}, .spans = {}};
        for (const flat::Clip& clip : opened->rig.clips) {
            const std::string address = std::format("{}/clips/{}", split_address.stem, clip.name);
            out.duration = std::max(out.duration, static_cast<double>(clip.duration));
            out.spans.push_back({.address = address, .label = clip.name, .start = 0, .end = clip.duration, .write = set_request(address, "duration")});
        }
        return out;
    }
    const flat::Clip* clip = opened->rig.clip(split_address.inside[1]);
    if (!clip) return std::unexpected(std::format("`{}` has no clip `{}`", split_address.stem, split_address.inside[1]));
    const auto written_clips = clips.items();
    const Node written = *std::ranges::find_if(written_clips, [&](const Node& one) { return one["name"].text() == clip->name; });
    agent::DesignTime out{.duration = clip->duration, .rate = 60, .markers = {}, .spans = {}};
    for (const std::string_view list : track_lists) {
        const auto tracks = written[list].items();
        for (std::size_t index = 0; index < tracks.size(); ++index) {
            const std::vector<double> times = key_times(tracks[index]);
            if (times.empty()) continue;
            const std::string label = track_label(tracks[index], list);
            out.spans.push_back({.address = std::format("{}/clips/{}/{}/{}", split_address.stem, clip->name, list, index), .label = label, .start = times.front(), .end = times.back(), .write = {}});
            for (const double time : times) out.markers.push_back({.name = std::format("{} @ {} s", label, rounded(time)), .time = time});
        }
    }
    std::ranges::stable_sort(out.markers, {}, &agent::TimeMarker::time);
    return out;
}

std::vector<std::string> Rigs::formats() const { return {std::string(agent::rgba8)}; }

namespace {

// A rig's picture at a moment: the surface, and each node id the renderer was given with the addresses it stands for
// (the attachment, its slot, the slot's bone).
struct Drawn {
    mrender::raster::Surface surface;
    std::vector<std::vector<std::string>> nodes;  // by id − 1
    mrender::CpuRenderer renderer;
};

// The picture of `of` at `time` and `scale_asked`, each picture item a node the renderer is told of (`objects`: the
// pixels' nodes kept).
std::expected<Drawn, std::string> draw(const std::filesystem::path& directory, std::string_view of, double time, double scale_asked, bool objects) {
    if (of.empty()) return std::unexpected(std::string("a directory draws a rig at a time: `at` names a rig or one of its clips (ask `tree`)"));
    if (!(scale_asked > 0) || scale_asked > 16) return std::unexpected(std::string("`scale` is pixels a unit, more than 0 and at most 16"));
    const Address split_address = split(of);
    auto opened = open(directory / os::fs::from_utf8(split_address.stem + std::string(suffix)));
    if (!opened) return std::unexpected(opened.error());
    std::optional<std::string_view> clip;
    if (split_address.inside.size() >= 2 && split_address.inside[0] == "clips") clip = split_address.inside[1];
    const skeleton::rig::Document& rig = opened->rig;
    auto pose = pose_of(rig, clip, time);
    if (!pose) return std::unexpected(pose.error());
    const auto items = flat::drawn(rig.rig, *pose);
    // The frame: where the rig goes over the clip (the setup pose and 16 moments), so its moments share one.
    Frame frame;
    bool any = false;
    {
        auto setup = pose_of(rig, std::nullopt, 0);
        grow(frame, any, flat::drawn(rig.rig, *setup), *setup);
        if (clip)
            for (int step = 0; step <= 16; ++step) {
                auto moment = pose_of(rig, clip, rig.clip(*clip)->duration * step / 16.0);
                grow(frame, any, flat::drawn(rig.rig, *moment), *moment);
            }
    }
    constexpr float margin = 8;
    const auto scale = static_cast<float>(scale_asked);
    const float width_units = frame.right - frame.left + 2 * margin, height_units = frame.top - frame.bottom + 2 * margin;
    const int width = std::clamp(static_cast<int>(std::ceil(width_units * scale)), 1, 4096), height = std::clamp(static_cast<int>(std::ceil(height_units * scale)), 1, 4096);
    // y up in the rig, down in the picture.
    const auto place = [&](flat::Vec2 at) { return mrender::Point{(at.x - frame.left + margin) * scale, (frame.top + margin - at.y) * scale}; };
    // The pictures beside the rig, premultiplied; one not there or not a PNG is drawn in its colour alone.
    mrender::ImageStore images;
    std::map<std::string, std::optional<mrender::ImageRef>, std::less<>> loaded;
    const auto image_of = [&](const std::string& path) -> std::optional<mrender::ImageRef> {
        if (path.empty()) return std::nullopt;
        if (const auto found = loaded.find(path); found != loaded.end()) return found->second;
        std::optional<mrender::ImageRef> out;
        if (auto bytes = os::fs::read(directory / os::fs::from_utf8(path))) {
            const auto* data = reinterpret_cast<const std::uint8_t*>(bytes->data());
            if (auto image = mlibs::image::decode_png({data, bytes->size()})) {
                std::vector<mrender::raster::Rgba8> pixels(static_cast<std::size_t>(image->width) * image->height);
                for (std::size_t index = 0; index < pixels.size(); ++index) {
                    const std::uint8_t* rgba = image->rgba.data() + index * 4;
                    const auto times = [&](std::uint8_t channel) {
                        return image->alpha == mlibs::image::Alpha::premultiplied ? channel : static_cast<std::uint8_t>((channel * rgba[3] + 127) / 255);
                    };
                    pixels[index] = {times(rgba[0]), times(rgba[1]), times(rgba[2]), rgba[3]};
                }
                out = images.add(image->width, image->height, std::move(pixels));
            }
        }
        loaded.emplace(path, out);
        return out;
    };
    // Each picture item's node: its attachment in the skin it came from, its slot, the slot's bone.
    const flat::Definition& definition = rig.rig.definition();
    Drawn out{.surface = mrender::raster::Surface(width, height), .nodes = {}, .renderer = {}};
    const auto node_of = [&](const flat::Draw& item) {
        const std::string& name = pose->attachment(item.slot);
        const flat::Skin& skin = definition.skins.front();
        std::vector<std::string> addresses;
        for (std::size_t index = 0; index < skin.entries.size(); ++index)
            if (skin.entries[index].slot == item.slot && skin.entries[index].name == name)
                addresses.push_back(std::format("{}/skins/{}/{}", split_address.stem, skin.name, index));
        const flat::Slot& slot = definition.slots[item.slot];
        addresses.push_back(std::format("{}/slots/{}", split_address.stem, slot.name));
        addresses.push_back(std::format("{}/bones/{}", split_address.stem, definition.bones[slot.bone].name));
        out.nodes.push_back(std::move(addresses));
        return static_cast<std::uint32_t>(out.nodes.size());
    };
    mrender::DisplayList list;
    for (const flat::Draw& item : items) {
        std::vector<mrender::Point> positions;
        for (const flat::Vec2& at : item.positions) positions.push_back(place(at));
        if (item.kind == flat::Draw::Kind::mask) {
            list.push_matte(item.inverted ? mrender::MatteMode::alpha_inverted : mrender::MatteMode::alpha);
            mrender::Path outline;
            for (std::size_t index = 0; index < positions.size(); ++index) index == 0 ? outline.move_to(positions[index]) : outline.line_to(positions[index]);
            outline.close();
            list.fill_path(outline, mrender::FillRule::nonzero, mrender::Paint::solid({1, 1, 1, 1}));
            list.matte_content();
        } else {
            list.begin_node(node_of(item));
            if (const auto picture = image_of(item.path)) {
                std::vector<mrender::Point> uvs;
                for (const flat::Vec2& uv : item.uvs) uvs.push_back({uv.x, uv.y});
                list.draw_mesh(*picture, positions, uvs, item.triangles, mrender::Sampling::linear, item.colour.a);
            } else {
                mrender::Path triangles;
                for (std::size_t index = 0; index + 2 < item.triangles.size(); index += 3)
                    triangles.move_to(positions[item.triangles[index]]).line_to(positions[item.triangles[index + 1]]).line_to(positions[item.triangles[index + 2]]).close();
                list.fill_path(triangles, mrender::FillRule::nonzero, mrender::Paint::solid({item.colour.r, item.colour.g, item.colour.b, item.colour.a}));
            }
            list.end_node();
        }
        for (std::uint8_t closed = 0; closed < item.closes; ++closed) list.pop_matte();
    }
    // The bones over the picture, from each one's place to its tip.
    mrender::Path bones;
    for (std::size_t index = 0; index < definition.bones.size(); ++index) {
        const flat::Affine& world = pose->worlds()[index];
        const flat::Vec2 tip = world.apply({std::max(definition.bones[index].length, 2.0f), 0});
        bones.move_to(place({world.x, world.y})).line_to(place(tip));
    }
    list.stroke_path(bones, {.width = 1.5f, .cap = mrender::LineCap::round}, mrender::Paint::solid({0.15f, 0.16f, 0.2f, 0.7f}));
    out.renderer.render(list, out.surface, {.images = &images}, {.object_ids = objects, .background = mrender::Color::white()});
    return out;
}

}  // namespace

std::expected<agent::Picture, std::string> Rigs::preview(const agent::PreviewAsk& ask) {
    if (!ask.asset.empty()) return std::unexpected(std::format("the rigs draw a rig, not the asset `{}` (its picture is the subject `asset`'s)", ask.asset));
    auto drawn = draw(directory_, ask.at, ask.time, ask.scale, false);
    if (!drawn) return std::unexpected(drawn.error());
    const auto& surface = drawn->surface;
    agent::Picture picture{.format = std::string(agent::rgba8), .width = static_cast<std::uint32_t>(surface.width()), .height = static_cast<std::uint32_t>(surface.height()), .bytes = {}};
    const auto bytes = surface.bytes();  // over an opaque background: the same as straight alpha
    picture.bytes.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return picture;
}

std::expected<std::vector<std::string>, std::string> Rigs::at(std::string_view of, double x, double y, double time) {
    auto drawn = draw(directory_, of, time, 1, true);
    if (!drawn) return std::unexpected(drawn.error());
    const int width = drawn->surface.width(), height = drawn->surface.height();
    const auto pixel_x = static_cast<int>(std::floor(x)), pixel_y = static_cast<int>(std::floor(y));
    if (pixel_x < 0 || pixel_y < 0 || pixel_x >= width || pixel_y >= height) return std::unexpected(std::format("({}, {}) is outside the picture ({} × {})", x, y, width, height));
    const std::uint32_t id = drawn->renderer.object_at(pixel_x, pixel_y, width);
    if (id == 0 || id > drawn->nodes.size()) return std::vector<std::string>{};
    return drawn->nodes[id - 1];
}


}  // namespace hanim::rig::tool
