// hanim.skeleton.rig: a rig document (`rig@1`) read by name into hanim.skeleton:flat's definition, checked, with its clips.
module hanim.skeleton.rig;

import std;
import mlibs.json;
import mlibs.xdef;

namespace hanim::skeleton::rig {

namespace {

using mlibs::json::Node;
using mlibs::json::Problem;

constexpr std::string_view shape = R"({ "$format": "rig@1", "rig": { "bones": [ … ], "slots": [ … ], "skins": [ … ], "clips": [ … ] } })";
constexpr std::string_view ease_forms = "a name (smoothstep, out_cubic), cubic-bezier(0.2, 0, 0, 1) or steps(4, jump-end)";

struct Reader {
    const mlibs::json::Document& document;
    flat::Definition             definition;
    Document                     out;

    [[nodiscard]] Problem problem(const Node& at, std::string message, std::string hint = {}) const {
        return document.problem(at, std::move(message), std::move(hint));
    }
    [[nodiscard]] std::optional<Problem> keys(const Node& object, std::initializer_list<std::string_view> allowed, std::string_view what) const {
        if (!object.is_object()) return problem(object, std::format("{} is an object", what));
        for (const auto& [key, value] : object.members())
            if (key != "doc" && !std::ranges::contains(allowed, key)) {
                std::string listed;
                for (const auto name : allowed) listed += std::format("{}`{}`", listed.empty() ? "" : ", ", name);
                return problem(value, std::format("`{}` is not a key of {}", key, what), std::format("its keys are {}, and `doc`", listed));
            }
        return std::nullopt;
    }
    [[nodiscard]] std::optional<Problem> list(const Node& node, std::string_view what) const {
        if (node && !node.is_array()) return problem(node, std::format("{} is a list", what));
        return std::nullopt;
    }
    // A finite number (the default when the member is absent).
    [[nodiscard]] std::expected<float, Problem> number(const Node& node, std::string_view what, float otherwise = 0) const {
        if (!node) return otherwise;
        const auto value = node.number();
        if (!value || !std::isfinite(*value)) return std::unexpected(problem(node, std::format("{} is a number", what)));
        return static_cast<float>(*value);
    }
    [[nodiscard]] std::expected<std::int32_t, Problem> whole(const Node& node, std::string_view what, std::int32_t otherwise = 0) const {
        if (!node) return otherwise;
        const auto value = node.integer();
        if (!value || *value < -1'000'000 || *value > 1'000'000) return std::unexpected(problem(node, std::format("{} is a whole number", what)));
        return static_cast<std::int32_t>(*value);
    }
    [[nodiscard]] std::expected<bool, Problem> flag(const Node& node, std::string_view what, bool otherwise = false) const {
        if (!node) return otherwise;
        const auto value = node.boolean();
        if (!value) return std::unexpected(problem(node, std::format("{} is true or false", what)));
        return *value;
    }
    [[nodiscard]] std::expected<flat::Vec2, Problem> pair(const Node& node, std::string_view what, flat::Vec2 otherwise = {}) const {
        if (!node) return otherwise;
        const auto items = node.items();
        if (!node.is_array() || items.size() != 2 || !items[0].number() || !items[1].number() || !std::isfinite(*items[0].number()) || !std::isfinite(*items[1].number()))
            return std::unexpected(problem(node, std::format("{} is [x, y]", what)));
        return flat::Vec2{static_cast<float>(*items[0].number()), static_cast<float>(*items[1].number())};
    }
    [[nodiscard]] std::expected<flat::Colour, Problem> colour(const Node& node) const {
        if (!node) return flat::Colour{};
        const auto items = node.items();
        const bool four = node.is_array() && (items.size() == 3 || items.size() == 4) && std::ranges::all_of(items, [](const Node& item) {
            const auto value = item.number();
            return value && *value >= 0 && *value <= 1;
        });
        if (!four) return std::unexpected(problem(node, "a colour is [r, g, b] or [r, g, b, a], each 0 … 1"));
        return flat::Colour{static_cast<float>(*items[0].number()), static_cast<float>(*items[1].number()), static_cast<float>(*items[2].number()),
                            items.size() == 4 ? static_cast<float>(*items[3].number()) : 1.0f};
    }
    [[nodiscard]] std::expected<Ease, Problem> ease(const Node& node) const {
        if (!node) return Ease{};
        const auto text = node.text();
        const auto parsed = text ? parse_ease(*text) : std::nullopt;
        if (!parsed || !parsed->valid()) return std::unexpected(problem(node, "not an ease", std::string(ease_forms)));
        return *parsed;
    }
    [[nodiscard]] std::expected<std::string, Problem> name(const Node& object, std::string_view what) const {
        const auto text = object["name"].text();
        if (!text || text->empty()) return std::unexpected(problem(object["name"] ? object["name"] : object, std::format("{} has a `name`, a text", what)));
        return *text;
    }
    // An index by name among `names`, named at `node`.
    [[nodiscard]] std::expected<std::uint32_t, Problem> by_name(const Node& node, std::span<const std::string> names, std::string_view what, std::size_t before = ~std::size_t{0}) const {
        const auto text = node.text();
        if (!text) return std::unexpected(problem(node ? node : node, std::format("a {}'s name, a text", what)));
        const auto found = std::ranges::find(names, *text);
        if (found == names.end() || static_cast<std::size_t>(found - names.begin()) >= before) {
            std::string known;
            for (std::size_t index = 0; index < std::min(names.size(), before) && index < 12; ++index) known += std::format("{}`{}`", known.empty() ? "" : ", ", names[index]);
            return std::unexpected(problem(node, std::format("`{}` is no {}{}", *text, what, before == ~std::size_t{0} ? "" : " before it"),
                                           known.empty() ? std::string() : std::format("name one of {}", known)));
        }
        return static_cast<std::uint32_t>(found - names.begin());
    }

    std::vector<std::string> bone_names, slot_names, ik_names;

    [[nodiscard]] std::optional<Problem> bones(const Node& list) {
        if (auto wrong = this->list(list, "`bones`")) return wrong;
        for (const Node& node : list.items()) {
            if (auto wrong = keys(node, {"name", "parent", "length", "x", "y", "rotation", "scale", "shear", "inherit", "at"}, "a bone")) return wrong;
            flat::Bone bone;
            auto named = name(node, "a bone");
            if (!named) return named.error();
            if (std::ranges::contains(bone_names, *named)) return problem(node["name"], std::format("a second bone `{}`", *named), "give each bone its own name");
            bone.name = *named;
            if (const Node parent = node["parent"]) {
                auto index = by_name(parent, bone_names, "bone", bone_names.size());
                if (!index) return index.error();
                bone.parent = static_cast<std::int32_t>(*index);
            }
            auto length = number(node["length"], "`length`");
            auto x = number(node["x"], "`x`");
            auto y = number(node["y"], "`y`");
            auto rotation = number(node["rotation"], "`rotation` (degrees)");
            auto scale = pair(node["scale"], "`scale`", {1, 1});
            auto shear = pair(node["shear"], "`shear` (degrees)");
            for (const auto* failed : {&length, &x, &y, &rotation})
                if (!*failed) return failed->error();
            if (!scale) return scale.error();
            if (!shear) return shear.error();
            if (scale->x == 0 || scale->y == 0) return problem(node["scale"], "a scale of 0", "a bone's scale is not 0 on either axis");
            bone.length = *length;
            bone.position = {*x, *y};
            bone.rotation = *rotation;
            bone.scale = *scale;
            bone.shear = *shear;
            if (const Node inherit = node["inherit"]) {
                constexpr std::array<std::pair<std::string_view, flat::Inherit>, 5> forms{{{"normal", flat::Inherit::normal},
                                                                                           {"only_translation", flat::Inherit::only_translation},
                                                                                           {"no_rotation_or_reflection", flat::Inherit::no_rotation_or_reflection},
                                                                                           {"no_scale", flat::Inherit::no_scale},
                                                                                           {"no_scale_or_reflection", flat::Inherit::no_scale_or_reflection}}};
                const auto found = std::ranges::find(forms, inherit.text().value_or(""), &std::pair<std::string_view, flat::Inherit>::first);
                if (found == forms.end())
                    return problem(inherit, "not a way to inherit", "normal, only_translation, no_rotation_or_reflection, no_scale or no_scale_or_reflection");
                bone.inherit = found->second;
            }
            if (auto at = pair(node["at"], "`at`"); !at) return at.error();
            bone_names.push_back(bone.name);
            definition.bones.push_back(std::move(bone));
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<Problem> slots(const Node& list) {
        if (auto wrong = this->list(list, "`slots`")) return wrong;
        for (const Node& node : list.items()) {
            if (auto wrong = keys(node, {"name", "bone", "colour", "attachment", "blend", "at"}, "a slot")) return wrong;
            flat::Slot slot;
            auto named = name(node, "a slot");
            if (!named) return named.error();
            if (std::ranges::contains(slot_names, *named)) return problem(node["name"], std::format("a second slot `{}`", *named), "give each slot its own name");
            slot.name = *named;
            auto bone = by_name(node["bone"] ? node["bone"] : node, bone_names, "bone");
            if (!bone) return bone.error();
            slot.bone = *bone;
            auto colour = this->colour(node["colour"]);
            if (!colour) return colour.error();
            slot.colour = *colour;
            if (const Node attachment = node["attachment"]) {
                if (!attachment.is_string()) return problem(attachment, "`attachment` is the name of what the slot shows at setup");
                slot.attachment = *attachment.text();
            }
            if (const Node blend = node["blend"]) {
                constexpr std::array<std::pair<std::string_view, flat::Blend>, 4> forms{
                    {{"normal", flat::Blend::normal}, {"additive", flat::Blend::additive}, {"multiply", flat::Blend::multiply}, {"screen", flat::Blend::screen}}};
                const auto found = std::ranges::find(forms, blend.text().value_or(""), &std::pair<std::string_view, flat::Blend>::first);
                if (found == forms.end()) return problem(blend, "not a blend", "normal, additive, multiply or screen");
                slot.blend = found->second;
            }
            if (auto at = pair(node["at"], "`at`"); !at) return at.error();
            slot_names.push_back(slot.name);
            definition.slots.push_back(std::move(slot));
        }
        return std::nullopt;
    }

    [[nodiscard]] std::expected<flat::Influence, Problem> influence(const Node& node, bool alone) const {
        if (auto wrong = keys(node, {"bone", "at", "weight"}, "an influence")) return std::unexpected(*wrong);
        auto bone = by_name(node["bone"] ? node["bone"] : node, bone_names, "bone");
        if (!bone) return std::unexpected(bone.error());
        auto at = pair(node["at"], "`at`");
        if (!at) return std::unexpected(at.error());
        if (!node["at"]) return std::unexpected(problem(node, "an influence has its place `at`, [x, y] in its bone's space"));
        auto weight = number(node["weight"], "`weight`", alone ? 1.0f : 0.0f);
        if (!weight) return std::unexpected(weight.error());
        if (!alone && !node["weight"]) return std::unexpected(problem(node, "one of several influences has its `weight`"));
        return flat::Influence{.bone = *bone, .at = *at, .weight = *weight};
    }
    [[nodiscard]] std::expected<std::vector<flat::Vertex>, Problem> vertices(const Node& list) const {
        if (!list.is_array()) return std::unexpected(problem(list, "`vertices` is a list: each vertex one influence { \"bone\", \"at\" } or a list of them with weights"));
        std::vector<flat::Vertex> out;
        for (const Node& node : list.items()) {
            flat::Vertex vertex;
            if (node.is_array()) {
                for (const Node& one : node.items()) {
                    auto read_one = influence(one, false);
                    if (!read_one) return std::unexpected(read_one.error());
                    vertex.influences.push_back(*read_one);
                }
                if (vertex.influences.empty()) return std::unexpected(problem(node, "a vertex has an influence at least"));
            } else {
                auto read_one = influence(node, true);
                if (!read_one) return std::unexpected(read_one.error());
                vertex.influences.push_back(*read_one);
            }
            double total = 0;
            for (const flat::Influence& one : vertex.influences) total += one.weight;
            if (std::abs(total - 1.0) > 1e-3) return std::unexpected(problem(node, std::format("the weights add to {}, not 1", total), "give weights that add to 1"));
            out.push_back(std::move(vertex));
        }
        return out;
    }
    void picture(const std::string& path) {
        if (!path.empty() && !std::ranges::contains(out.pictures, path)) out.pictures.push_back(path);
    }

    [[nodiscard]] std::expected<flat::Attachment, Problem> attachment(const Node& node) {
        std::size_t forms = 0;
        for (const std::string_view key : {"region", "mesh", "mask"}) forms += node[key] ? 1 : 0;
        if (forms != 1) return std::unexpected(problem(node, "an attachment is one of `region`, `mesh` or `mask`"));
        if (const Node region = node["region"]) {
            if (auto wrong = keys(region, {"path", "x", "y", "rotation", "scale", "width", "height", "colour"}, "a region")) return std::unexpected(*wrong);
            flat::Region out_region;
            out_region.path = region["path"].text().value_or("");
            auto x = number(region["x"], "`x`");
            auto y = number(region["y"], "`y`");
            auto rotation = number(region["rotation"], "`rotation`");
            auto width = number(region["width"], "`width`");
            auto height = number(region["height"], "`height`");
            for (const auto* failed : {&x, &y, &rotation, &width, &height})
                if (!*failed) return std::unexpected(failed->error());
            auto scale = pair(region["scale"], "`scale`", {1, 1});
            if (!scale) return std::unexpected(scale.error());
            auto tint = colour(region["colour"]);
            if (!tint) return std::unexpected(tint.error());
            if (*width <= 0 || *height <= 0) return std::unexpected(problem(region, "a region has a `width` and a `height`, more than zero (the picture's pixels)"));
            out_region.position = {*x, *y};
            out_region.rotation = *rotation;
            out_region.scale = *scale;
            out_region.width = *width;
            out_region.height = *height;
            out_region.colour = *tint;
            picture(out_region.path);
            return out_region;
        }
        if (const Node mesh = node["mesh"]) {
            if (auto wrong = keys(mesh, {"path", "uvs", "vertices", "triangles", "colour"}, "a mesh")) return std::unexpected(*wrong);
            flat::Mesh out_mesh;
            out_mesh.path = mesh["path"].text().value_or("");
            auto read_vertices = vertices(mesh["vertices"]);
            if (!read_vertices) return std::unexpected(read_vertices.error());
            out_mesh.vertices = std::move(*read_vertices);
            if (!mesh["uvs"].is_array() || mesh["uvs"].size() != out_mesh.vertices.size())
                return std::unexpected(problem(mesh["uvs"] ? mesh["uvs"] : mesh, std::format("a mesh has one uv ([u, v], the picture's pixels) a vertex: {} of them", out_mesh.vertices.size())));
            for (const Node& uv : mesh["uvs"].items()) {
                auto read_uv = pair(uv, "a uv");
                if (!read_uv) return std::unexpected(read_uv.error());
                out_mesh.uvs.push_back(*read_uv);
            }
            const Node triangles = mesh["triangles"];
            if (!triangles.is_array() || triangles.size() % 3 != 0 || triangles.size() == 0)
                return std::unexpected(problem(triangles ? triangles : mesh, "`triangles` is a list of vertex indices, three a triangle"));
            for (const Node& index : triangles.items()) {
                const auto value = index.integer();
                if (!value || *value < 0 || static_cast<std::size_t>(*value) >= out_mesh.vertices.size())
                    return std::unexpected(problem(index, std::format("a triangle names a vertex 0 … {}", out_mesh.vertices.size() - 1)));
                out_mesh.triangles.push_back(static_cast<std::uint16_t>(*value));
            }
            auto tint = colour(mesh["colour"]);
            if (!tint) return std::unexpected(tint.error());
            out_mesh.colour = *tint;
            picture(out_mesh.path);
            return out_mesh;
        }
        const Node mask = node["mask"];
        if (auto wrong = keys(mask, {"vertices", "until", "inverted"}, "a mask")) return std::unexpected(*wrong);
        flat::Mask out_mask;
        auto read_vertices = vertices(mask["vertices"]);
        if (!read_vertices) return std::unexpected(read_vertices.error());
        if (read_vertices->size() < 3) return std::unexpected(problem(mask["vertices"], "a mask's outline has three vertices at least"));
        out_mask.vertices = std::move(*read_vertices);
        if (const Node until = mask["until"]) {
            auto slot = by_name(until, slot_names, "slot");
            if (!slot) return std::unexpected(slot.error());
            out_mask.until = slot_names[*slot];
        }
        auto inverted = flag(mask["inverted"], "`inverted`");
        if (!inverted) return std::unexpected(inverted.error());
        out_mask.inverted = *inverted;
        return out_mask;
    }

    [[nodiscard]] std::optional<Problem> skins(const Node& list) {
        if (auto wrong = this->list(list, "`skins`")) return wrong;
        std::vector<std::string> names;
        for (const Node& node : list.items()) {
            if (auto wrong = keys(node, {"name", "attachments"}, "a skin")) return wrong;
            flat::Skin skin;
            auto named = name(node, "a skin");
            if (!named) return named.error();
            if (std::ranges::contains(names, *named)) return problem(node["name"], std::format("a second skin `{}`", *named));
            skin.name = *named;
            if (auto wrong = this->list(node["attachments"], "`attachments`")) return wrong;
            for (const Node& entry : node["attachments"].items()) {
                if (auto wrong = keys(entry, {"slot", "name", "region", "mesh", "mask"}, "an attachment")) return wrong;
                auto slot = by_name(entry["slot"] ? entry["slot"] : entry, slot_names, "slot");
                if (!slot) return slot.error();
                auto entry_name = name(entry, "an attachment");
                if (!entry_name) return entry_name.error();
                if (skin.find(*slot, *entry_name)) return problem(entry["name"], std::format("slot `{}` has a second attachment `{}` in this skin", slot_names[*slot], *entry_name));
                auto read_attachment = attachment(entry);
                if (!read_attachment) return read_attachment.error();
                skin.entries.push_back({.slot = *slot, .name = *entry_name, .attachment = std::move(*read_attachment)});
            }
            names.push_back(skin.name);
            definition.skins.push_back(std::move(skin));
        }
        return std::nullopt;
    }

    [[nodiscard]] std::expected<std::vector<std::uint32_t>, Problem> bone_list(const Node& node) const {
        if (!node.is_array() || node.size() == 0) return std::unexpected(problem(node, "`bones` is a list of bone names, one at least"));
        std::vector<std::uint32_t> out;
        for (const Node& item : node.items()) {
            auto index = by_name(item, bone_names, "bone");
            if (!index) return std::unexpected(index.error());
            out.push_back(*index);
        }
        return out;
    }

    [[nodiscard]] std::optional<Problem> constraints(const Node& rig) {
        if (auto wrong = list(rig["ik"], "`ik`")) return wrong;
        for (const Node& node : rig["ik"].items()) {
            if (auto wrong = keys(node, {"name", "bones", "target", "mix", "bend", "stretch", "compress", "order"}, "an IK")) return wrong;
            flat::Ik ik;
            auto named = name(node, "an IK");
            if (!named) return named.error();
            if (std::ranges::contains(ik_names, *named)) return problem(node["name"], std::format("a second IK `{}`", *named));
            ik.name = *named;
            auto bones = bone_list(node["bones"]);
            if (!bones) return bones.error();
            ik.bones = std::move(*bones);
            auto target = by_name(node["target"] ? node["target"] : node, bone_names, "bone");
            if (!target) return target.error();
            ik.target = *target;
            auto mix = number(node["mix"], "`mix`", 1);
            auto bend = whole(node["bend"], "`bend`", 1);
            auto stretch = flag(node["stretch"], "`stretch`");
            auto compress = flag(node["compress"], "`compress`");
            auto order = whole(node["order"], "`order`");
            if (!mix) return mix.error();
            if (!bend) return bend.error();
            if (!stretch) return stretch.error();
            if (!compress) return compress.error();
            if (!order) return order.error();
            if (*bend != 1 && *bend != -1) return problem(node["bend"], "`bend` is 1 or -1: the side the elbow takes");
            ik.mix = *mix;
            ik.bend = *bend;
            ik.stretch = *stretch;
            ik.compress = *compress;
            ik.order = *order;
            ik_names.push_back(ik.name);
            definition.ik.push_back(std::move(ik));
        }
        if (auto wrong = list(rig["transforms"], "`transforms`")) return wrong;
        for (const Node& node : rig["transforms"].items()) {
            if (auto wrong = keys(node, {"name", "bones", "target", "mix_rotate", "mix_x", "mix_y", "mix_scale_x", "mix_scale_y", "offset_rotation", "offset", "offset_scale", "order"},
                                  "a transform constraint"))
                return wrong;
            flat::Transform one;
            auto named = name(node, "a transform constraint");
            if (!named) return named.error();
            one.name = *named;
            auto bones = bone_list(node["bones"]);
            if (!bones) return bones.error();
            one.bones = std::move(*bones);
            auto target = by_name(node["target"] ? node["target"] : node, bone_names, "bone");
            if (!target) return target.error();
            one.target = *target;
            auto rotate = number(node["mix_rotate"], "`mix_rotate`", 1);
            auto x = number(node["mix_x"], "`mix_x`", 1);
            auto y = number(node["mix_y"], "`mix_y`", 1);
            auto scale_x = number(node["mix_scale_x"], "`mix_scale_x`");
            auto scale_y = number(node["mix_scale_y"], "`mix_scale_y`");
            auto offset_rotation = number(node["offset_rotation"], "`offset_rotation`");
            for (const auto* failed : {&rotate, &x, &y, &scale_x, &scale_y, &offset_rotation})
                if (!*failed) return failed->error();
            auto offset = pair(node["offset"], "`offset`");
            auto offset_scale = pair(node["offset_scale"], "`offset_scale`");
            auto order = whole(node["order"], "`order`");
            if (!offset) return offset.error();
            if (!offset_scale) return offset_scale.error();
            if (!order) return order.error();
            one.mix_rotate = *rotate, one.mix_x = *x, one.mix_y = *y, one.mix_scale_x = *scale_x, one.mix_scale_y = *scale_y;
            one.offset_rotation = *offset_rotation, one.offset = *offset, one.offset_scale = *offset_scale, one.order = *order;
            definition.transforms.push_back(std::move(one));
        }
        if (auto wrong = list(rig["paths"], "`paths`")) return wrong;
        for (const Node& node : rig["paths"].items()) {
            if (auto wrong = keys(node, {"name", "bones", "bone", "points", "curve", "position", "spacing", "mix_rotate", "mix_x", "mix_y", "offset_rotation", "order"},
                                  "a path constraint"))
                return wrong;
            flat::Path one;
            auto named = name(node, "a path constraint");
            if (!named) return named.error();
            one.name = *named;
            auto bones = bone_list(node["bones"]);
            if (!bones) return bones.error();
            one.bones = std::move(*bones);
            auto bone = by_name(node["bone"] ? node["bone"] : node, bone_names, "bone");
            if (!bone) return bone.error();
            one.bone = *bone;
            std::vector<flat::Vec2> points;
            if (!node["points"].is_array()) return problem(node["points"] ? node["points"] : node, "`points` is a list of [x, y] in the path's bone's space");
            for (const Node& point : node["points"].items()) {
                auto read_point = pair(point, "a point");
                if (!read_point) return read_point.error();
                points.push_back(*read_point);
            }
            auto curve = flag(node["curve"], "`curve`");
            if (!curve) return curve.error();
            if (*curve) {
                if (points.size() < 4 || (points.size() - 1) % 3 != 0) return problem(node["points"], "a curve's points are p0 c1 c2 p1 c1 c2 p2 …: 3n + 1 of them, n ≥ 1");
                points = flat::flatten(points);
            }
            if (points.size() < 2) return problem(node["points"], "a path has two points at least");
            one.points = std::move(points);
            auto position = number(node["position"], "`position`");
            auto spacing = number(node["spacing"], "`spacing`");
            auto rotate = number(node["mix_rotate"], "`mix_rotate`", 1);
            auto x = number(node["mix_x"], "`mix_x`", 1);
            auto y = number(node["mix_y"], "`mix_y`", 1);
            auto offset_rotation = number(node["offset_rotation"], "`offset_rotation`");
            for (const auto* failed : {&position, &spacing, &rotate, &x, &y, &offset_rotation})
                if (!*failed) return failed->error();
            auto order = whole(node["order"], "`order`");
            if (!order) return order.error();
            one.position = *position, one.spacing = *spacing, one.mix_rotate = *rotate, one.mix_x = *x, one.mix_y = *y;
            one.offset_rotation = *offset_rotation, one.order = *order;
            definition.paths.push_back(std::move(one));
        }
        return std::nullopt;
    }

    // Keys in time order, each at zero or more seconds; `last` the latest.
    template <class Key, class Each>
    [[nodiscard]] std::optional<Problem> keys_of(const Node& list, std::vector<Key>& out, float& last, Each&& each) const {
        if (!list.is_array() || list.size() == 0) return problem(list ? list : list, "`keys` is a list, one key at least");
        float before = -1;
        for (const Node& node : list.items()) {
            Key key{};
            auto time = number(node["time"], "`time`");
            if (!time) return time.error();
            if (!node["time"] || *time < 0) return problem(node["time"] ? node["time"] : node, "a key has its `time`, zero or more seconds");
            if (*time < before) return problem(node["time"], "keys are in time order", "give each key a time no earlier than the one before it");
            before = *time;
            key.time = *time;
            last = std::max(last, *time);
            if (auto wrong = each(node, key)) return wrong;
            out.push_back(std::move(key));
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<Problem> clips(const Node& list) {
        if (auto wrong = this->list(list, "`clips`")) return wrong;
        for (const Node& node : list.items()) {
            if (auto wrong = keys(node, {"name", "duration", "bones", "slots", "deforms", "ik", "at"}, "a clip")) return wrong;
            flat::Clip clip;
            auto named = name(node, "a clip");
            if (!named) return named.error();
            if (out.clip(*named)) return problem(node["name"], std::format("a second clip `{}`", *named));
            clip.name = *named;
            float last = 0;
            for (const std::string_view section : {"bones", "slots", "deforms", "ik"})
                if (auto wrong = this->list(node[section], std::format("a clip's `{}`", section))) return wrong;
            for (const Node& track : node["bones"].items()) {
                if (auto wrong = keys(track, {"bone", "channel", "keys"}, "a bone's track")) return wrong;
                flat::BoneTrack out_track;
                auto bone = by_name(track["bone"] ? track["bone"] : track, bone_names, "bone");
                if (!bone) return bone.error();
                out_track.bone = *bone;
                constexpr std::array<std::pair<std::string_view, flat::Channel>, 4> channels{
                    {{"translate", flat::Channel::translate}, {"scale", flat::Channel::scale}, {"shear", flat::Channel::shear}, {"rotate", flat::Channel::rotate}}};
                const auto found = std::ranges::find(channels, track["channel"].text().value_or(""), &std::pair<std::string_view, flat::Channel>::first);
                if (found == channels.end()) return problem(track["channel"] ? track["channel"] : track, "a bone's track has its `channel`", "translate, scale, shear or rotate");
                out_track.channel = found->second;
                const bool rotate = out_track.channel == flat::Channel::rotate;
                if (auto wrong = keys_of(track["keys"], out_track.keys, last, [&](const Node& key_node, flat::Key& key) -> std::optional<Problem> {
                        if (auto wrong_keys = keys(key_node, {"time", "value", "ease"}, "a key")) return wrong_keys;
                        if (rotate) {
                            auto value = number(key_node["value"], "a rotate key's `value` (degrees)");
                            if (!value) return value.error();
                            key.value = {*value, 0};
                        } else {
                            auto value = pair(key_node["value"], "a key's `value`", out_track.channel == flat::Channel::scale ? flat::Vec2{1, 1} : flat::Vec2{});
                            if (!value) return value.error();
                            key.value = *value;
                        }
                        auto eased = ease(key_node["ease"]);
                        if (!eased) return eased.error();
                        key.ease = *eased;
                        return std::nullopt;
                    }))
                    return wrong;
                clip.bones.push_back(std::move(out_track));
            }
            for (const Node& track : node["slots"].items()) {
                if (auto wrong = keys(track, {"slot", "attachment", "colour"}, "a slot's track")) return wrong;
                flat::SlotTrack out_track;
                auto slot = by_name(track["slot"] ? track["slot"] : track, slot_names, "slot");
                if (!slot) return slot.error();
                out_track.slot = *slot;
                if (const Node attachment = track["attachment"])
                    if (auto wrong = keys_of(attachment, out_track.attachment, last, [&](const Node& key_node, flat::AttachmentKey& key) -> std::optional<Problem> {
                            if (auto wrong_keys = keys(key_node, {"time", "name"}, "an attachment key")) return wrong_keys;
                            const auto shown = key_node["name"].text();
                            if (!shown) return problem(key_node, "an attachment key has its `name` (an empty one shows nothing)");
                            key.name = *shown;
                            return std::nullopt;
                        }))
                        return wrong;
                if (const Node colour_keys = track["colour"])
                    if (auto wrong = keys_of(colour_keys, out_track.colour, last, [&](const Node& key_node, flat::ColourKey& key) -> std::optional<Problem> {
                            if (auto wrong_keys = keys(key_node, {"time", "value", "ease"}, "a colour key")) return wrong_keys;
                            auto value = colour(key_node["value"]);
                            if (!value) return value.error();
                            auto eased = ease(key_node["ease"]);
                            if (!eased) return eased.error();
                            key.value = *value;
                            key.ease = *eased;
                            return std::nullopt;
                        }))
                        return wrong;
                clip.slots.push_back(std::move(out_track));
            }
            for (const Node& track : node["deforms"].items()) {
                if (auto wrong = keys(track, {"slot", "attachment", "keys"}, "a deform track")) return wrong;
                flat::DeformTrack out_track;
                auto slot = by_name(track["slot"] ? track["slot"] : track, slot_names, "slot");
                if (!slot) return slot.error();
                out_track.slot = *slot;
                const auto attachment = track["attachment"].text();
                if (!attachment) return problem(track, "a deform track names the `attachment` it bends");
                out_track.attachment = *attachment;
                if (auto wrong = keys_of(track["keys"], out_track.keys, last, [&](const Node& key_node, flat::DeformKey& key) -> std::optional<Problem> {
                        if (auto wrong_keys = keys(key_node, {"time", "offsets", "ease"}, "a deform key")) return wrong_keys;
                        if (!key_node["offsets"].is_array()) return problem(key_node, "a deform key has its `offsets`: [x, y] an influence");
                        for (const Node& offset : key_node["offsets"].items()) {
                            auto value = pair(offset, "an offset");
                            if (!value) return value.error();
                            key.offsets.push_back(*value);
                        }
                        auto eased = ease(key_node["ease"]);
                        if (!eased) return eased.error();
                        key.ease = *eased;
                        return std::nullopt;
                    }))
                    return wrong;
                clip.deforms.push_back(std::move(out_track));
            }
            for (const Node& track : node["ik"].items()) {
                if (auto wrong = keys(track, {"ik", "keys"}, "an IK track")) return wrong;
                flat::IkTrack out_track;
                auto ik = by_name(track["ik"] ? track["ik"] : track, ik_names, "IK");
                if (!ik) return ik.error();
                out_track.ik = *ik;
                if (auto wrong = keys_of(track["keys"], out_track.keys, last, [&](const Node& key_node, flat::IkKey& key) -> std::optional<Problem> {
                        if (auto wrong_keys = keys(key_node, {"time", "mix", "bend", "ease"}, "an IK key")) return wrong_keys;
                        auto mix = number(key_node["mix"], "`mix`", 1);
                        auto bend = whole(key_node["bend"], "`bend`", 1);
                        auto eased = ease(key_node["ease"]);
                        if (!mix) return mix.error();
                        if (!bend) return bend.error();
                        if (!eased) return eased.error();
                        if (*bend != 1 && *bend != -1) return problem(key_node["bend"], "`bend` is 1 or -1");
                        key.mix = *mix, key.bend = *bend, key.ease = *eased;
                        return std::nullopt;
                    }))
                    return wrong;
                clip.iks.push_back(std::move(out_track));
            }
            auto duration = number(node["duration"], "`duration` (seconds)", last);
            if (!duration) return duration.error();
            if (*duration < 0) return problem(node["duration"], "`duration` is zero or more seconds");
            clip.duration = *duration;
            if (auto at = pair(node["at"], "`at`"); !at) return at.error();
            out.clips.push_back(std::move(clip));
        }
        return std::nullopt;
    }

    // flat::Rig::make's own refusal ("bones[2] `arm`: …", "ik[0] …") at the pointer it names.
    [[nodiscard]] Problem refused(const Node& rig, const flat::Error& error) const {
        const std::string& text = error.text;
        const auto open = text.find('['), close = text.find(']');
        if (open != std::string::npos && close != std::string::npos && open < close) {
            const std::string section = text.substr(0, open), index = text.substr(open + 1, close - open - 1);
            if (const Node at = rig.at(std::format("/{}/{}", section, index))) return problem(at, text);
        }
        return problem(rig, text);
    }
};

}  // namespace

const flat::Clip* Document::clip(std::string_view name) const noexcept {
    const auto found = std::ranges::find(clips, name, &flat::Clip::name);
    return found == clips.end() ? nullptr : &*found;
}

std::expected<Document, Problem> read(std::string_view text, std::string_view file) {
    auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document) return std::unexpected(document.error());
    Reader reader{.document = *document, .definition = {}, .out = {}};
    const Node root = document->root();
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "rig", 1))
        return std::unexpected(reader.problem(root["$format"] ? root["$format"] : root, *wrong, std::string(shape)));
    for (const auto& [key, value] : root.members())
        if (key != "$format" && key != "rig") return std::unexpected(reader.problem(value, std::format("a rig document has no key `{}`", key), std::string(shape)));
    const Node rig = root["rig"];
    if (!rig.is_object()) return std::unexpected(reader.problem(rig ? rig : root, "a rig document holds its `rig`", std::string(shape)));
    if (auto wrong = reader.keys(rig, {"bones", "slots", "skins", "ik", "transforms", "paths", "clips"}, "a rig")) return std::unexpected(*wrong);
    if (!rig["bones"].is_array() || rig["bones"].size() == 0) return std::unexpected(reader.problem(rig["bones"] ? rig["bones"] : rig, "a rig has its `bones`, one at least"));
    if (auto wrong = reader.bones(rig["bones"])) return std::unexpected(*wrong);
    if (auto wrong = reader.slots(rig["slots"])) return std::unexpected(*wrong);
    if (auto wrong = reader.skins(rig["skins"])) return std::unexpected(*wrong);
    if (auto wrong = reader.constraints(rig)) return std::unexpected(*wrong);
    if (auto wrong = reader.clips(rig["clips"])) return std::unexpected(*wrong);
    auto made = flat::Rig::make(std::move(reader.definition));
    if (!made) return std::unexpected(reader.refused(rig, made.error()));
    reader.out.rig = std::move(*made);
    return std::move(reader.out);
}

}  // namespace hanim::skeleton::rig
