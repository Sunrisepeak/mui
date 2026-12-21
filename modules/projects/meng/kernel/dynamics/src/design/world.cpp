// meng.dynamics.design:world — a world's value read strictly, and built (see world.cppm).
module meng.dynamics.design;

import std;
import mlibs.json;
import mlibs.delivery;
import meng.dynamics.rigid3;

namespace meng::dynamics::design {

namespace {

struct Reader {
    std::vector<std::string> problems;

    void problem(const mlibs::json::Node& at, std::string what) { problems.push_back(std::format("{}: {}", at.pointer().empty() ? "/" : at.pointer(), what)); }

    template <std::size_t N>
    std::optional<std::array<double, N>> numbers(const mlibs::json::Node& node, std::string_view what) {
        if (!node.is_array() || node.size() != N) {
            problem(node, std::format("{} is {} numbers", what, N));
            return std::nullopt;
        }
        std::array<double, N> out{};
        for (std::size_t index = 0; index < N; ++index) {
            const auto number = node[index].number();
            if (!number || !std::isfinite(*number)) {
                problem(node[index], "is not a finite number");
                return std::nullopt;
            }
            out[index] = *number;
        }
        return out;
    }
    std::optional<double> number(const mlibs::json::Node& node, double least, double most, std::string_view what) {
        const auto value = node.number();
        if (!value || !std::isfinite(*value)) {
            problem(node, std::format("{} is a number", what));
            return std::nullopt;
        }
        if (*value < least || *value > most) {
            problem(node, std::format("{} {} is outside {} … {}", what, *value, least, most));
            return std::nullopt;
        }
        return *value;
    }
    // Members other than `known` are problems: a word that names nothing is said, never ignored.
    void only(const mlibs::json::Node& node, std::span<const std::string_view> known, std::string_view what) {
        for (const auto& [key, child] : node.members())
            if (std::ranges::find(known, key) == known.end()) {
                std::string listed;
                for (const std::string_view one : known) listed += (listed.empty() ? "" : ", ") + std::string(one);
                problem(child, std::format("{} has no `{}` (it has: {})", what, key, listed));
            }
    }

    ShapeSpec shape(const mlibs::json::Node& node) {
        ShapeSpec out;
        if (!node.is_object() || node.size() != 1) {
            problem(node, "a shape is one of {\"box\": [hx, hy, hz]}, {\"sphere\": r}, {\"capsule\": [half_height, r]}");
            return out;
        }
        if (const auto box = node["box"]) {
            if (const auto half = numbers<3>(box, "a box's half extents"))
                if (std::ranges::all_of(*half, [](double value) { return value > 0; })) out.half = *half;
                else problem(box, "a box's half extents are above 0");
        } else if (const auto sphere = node["sphere"]) {
            out.form = ShapeSpec::Form::sphere;
            out.radius = number(sphere, 1e-4, 1e4, "a sphere's radius").value_or(0.5);
        } else if (const auto capsule = node["capsule"]) {
            out.form = ShapeSpec::Form::capsule;
            if (const auto sizes = numbers<2>(capsule, "a capsule's half height and radius")) out.half_height = (*sizes)[0], out.radius = (*sizes)[1];
        } else {
            problem(node, std::format("`{}` is no shape (box, sphere, capsule)", node.members().front().first));
        }
        return out;
    }

    Entity entity(const mlibs::json::Node& node) {
        static constexpr std::array<std::string_view, 15> known{"id",       "label", "body",     "shape",    "character",  "at",       "turn",
                                                                "scale",    "velocity", "spin",  "material", "components", "seat",     "behavior", "look"};
        Entity out;
        if (!node.is_object()) {
            problem(node, "an entity is an object with an `id`");
            return out;
        }
        only(node, known, "an entity");
        out.id = node["id"].text().value_or("");
        if (out.id.empty() || !std::ranges::all_of(out.id, [](char letter) {
                return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '-' || letter == '_';
            }))
            problem(node["id"] ? node["id"] : node, "an entity's `id` is letters, digits, `-` and `_` (an address's word)");
        out.label = node["label"].text().value_or("");
        if (const auto body = node["body"]) {
            const std::string word = body.text().value_or("");
            if (word == "fixed") out.body = Body::fixed;
            else if (word == "kinematic") out.body = Body::kinematic;
            else if (word != "moving") problem(body, "`body` is `moving`, `fixed` or `kinematic`");
        }
        if (const auto character = node["character"]) {
            CharacterSpec spec;
            if (!character.is_object()) problem(character, "a character is {\"height\": h, \"radius\": r}");
            else {
                only(character, std::array<std::string_view, 2>{"height", "radius"}, "a character");
                if (character["height"]) spec.height = number(character["height"], 0.1, 100, "a character's height").value_or(spec.height);
                if (character["radius"]) spec.radius = number(character["radius"], 0.01, 10, "a character's radius").value_or(spec.radius);
            }
            out.character = spec;
            if (node["shape"] || node["body"]) problem(character, "a character has no `shape` or `body` of its own");
        } else if (const auto shape = node["shape"]) {
            out.shape = this->shape(shape);
        }
        if (const auto at = node["at"]) out.at = numbers<3>(at, "`at`").value_or(out.at);
        if (const auto turn = node["turn"]) {
            if (const auto read = numbers<4>(turn, "`turn` (a quaternion x, y, z, w)")) {
                const double length = std::sqrt((*read)[0] * (*read)[0] + (*read)[1] * (*read)[1] + (*read)[2] * (*read)[2] + (*read)[3] * (*read)[3]);
                if (std::abs(length - 1) > 1e-3) problem(turn, std::format("`turn` is a unit quaternion (its length {} is not 1)", length));
                else out.turn = *read;
            }
        }
        if (const auto scale = node["scale"]) {
            if (const auto read = numbers<3>(scale, "`scale`"))
                if (std::ranges::all_of(*read, [](double value) { return value > 0; })) out.scale = *read;
                else problem(scale, "`scale` is above 0 on each axis");
        }
        if (const auto velocity = node["velocity"]) out.velocity = numbers<3>(velocity, "`velocity`").value_or(out.velocity);
        if (const auto spin = node["spin"]) out.spin = numbers<3>(spin, "`spin`").value_or(out.spin);
        if (const auto material = node["material"]) {
            only(material, std::array<std::string_view, 3>{"density", "friction", "restitution"}, "a material");
            if (material["density"]) out.material.density = number(material["density"], 1, 1e6, "a density (kg/m³)").value_or(out.material.density);
            if (material["friction"]) out.material.friction = number(material["friction"], 0, 10, "a friction").value_or(out.material.friction);
            if (material["restitution"]) out.material.restitution = number(material["restitution"], 0, 1, "a restitution").value_or(out.material.restitution);
        }
        if (const auto components = node["components"]) {
            if (!components.is_object()) problem(components, "`components` is an object, a member a component");
            else out.components = components.dump();
        }
        if (const auto look = node["look"]) {
            only(look, std::array<std::string_view, 2>{"kind", "hash"}, "a look");
            mlibs::delivery::AssetRef reference{std::string(look["kind"].text().value_or("")), std::string(look["hash"].text().value_or(""))};
            if (const auto wrong = mlibs::delivery::check(reference)) problem(look, std::format("`look` is an asset by what it is, {{kind, hash}}: {}", *wrong));
            else out.look = std::move(reference);
        }
        if (const auto seat = node["seat"]; seat && seat.is_string()) {
            // A preset (the world plan §4.3): a player's seat, or a character's that any agent may play by its senses.
            const std::string preset(*seat.text());
            if (preset == "player") out.seat = SeatSpec{};
            else if (preset == "npc") out.seat = SeatSpec{.view = "senses", .tier = "human", .who = {"agent:*"}};
            else problem(seat, std::format("`{}` is no seat preset (`player`, `npc`, or {{\"view\", \"tier\", \"who\"}})", preset));
        } else if (seat) {
            SeatSpec spec;
            only(seat, std::array<std::string_view, 3>{"view", "tier", "who"}, "a seat");
            spec.view = seat["view"].text().value_or(spec.view);
            spec.tier = seat["tier"].text().value_or(spec.tier);
            if (spec.view != "player" && spec.view != "senses") problem(seat["view"], "a seat's `view` is `player` (what a person is shown) or `senses` (what it perceives)");
            if (spec.tier != "human" && spec.tier != "assist") problem(seat["tier"], "a seat's `tier` is `human` (as a person plays) or `assist` (privileged)");
            if (const auto who = seat["who"]) {
                spec.who.clear();
                for (const auto& one : who.items()) spec.who.push_back(one.text().value_or(""));
            }
            out.seat = spec;
        }
        out.behavior = node["behavior"].text().value_or("");
        return out;
    }

    CellsSpec cells(const mlibs::json::Node& node) {
        CellsSpec out;
        if (!node.is_object()) {
            problem(node, "`cells` is {\"legend\": {…}, \"rows\": […]}");
            return out;
        }
        only(node, std::array<std::string_view, 3>{"legend", "rows", "scenery"}, "a world's cells");
        for (const auto& [character, meaning] : node["legend"].members()) {
            if (character.size() != 1 || character[0] <= ' ' || character[0] > '~' || character == ".")
                problem(meaning, std::format("a legend's key is one printable character other than `.` (air), not `{}`", character));
            else if (!meaning.text() || meaning.text()->empty())
                problem(meaning, "a legend names a material (`stone`) or a role (`start`, `body:wood`)");
            else out.legend.emplace_back(character[0], std::string(*meaning.text()));
        }
        for (const auto& row : node["rows"].items()) {
            if (!row.text()) problem(row, "a row is a string, a character a cell");
            else if (!out.rows.empty() && row.text()->size() != out.rows.front().size())
                problem(row, std::format("every row is as wide as the first ({} cells, not {})", out.rows.front().size(), row.text()->size()));
            else out.rows.emplace_back(*row.text());
        }
        if (out.rows.empty() || out.rows.front().empty()) problem(node["rows"] ? node["rows"] : node, "cells have rows, at least one cell wide");
        for (const auto& area : node["scenery"].items()) {
            only(area, std::array<std::string_view, 2>{"at", "material"}, "scenery");
            SceneryArea made;
            if (const auto at = numbers<4>(area["at"], "scenery's `at` (left, top, width, height in cells)")) {
                for (std::size_t index = 0; index < 4; ++index) made.at[index] = static_cast<int>((*at)[index]);
                if (made.at[2] < 1 || made.at[3] < 1) problem(area["at"], "scenery is at least one cell wide and high");
            }
            made.material = area["material"].text().value_or("");
            if (made.material.empty()) problem(area, "scenery names its `material`");
            out.scenery.push_back(std::move(made));
        }
        return out;
    }
};

}  // namespace

std::string_view name_of(Body body) noexcept {
    switch (body) {
        case Body::moving: return "moving";
        case Body::fixed: return "fixed";
        case Body::kinematic: return "kinematic";
    }
    return "moving";
}

std::expected<WorldSpec, std::vector<std::string>> read_world(const mlibs::json::Node& value) {
    Reader reader;
    WorldSpec out;
    if (!value.is_object()) return std::unexpected(std::vector<std::string>{"/: a world is an object of `settings`, `cells` and `entities`"});
    reader.only(value, std::array<std::string_view, 7>{"label", "settings", "cells", "entities", "emitters", "components", "expectations"}, "a world");
    if (const auto label = value["label"]) {
        if (!label.text()) reader.problem(label, "`label` is a string: the world's name as shown");
        else out.label = *label.text();
    }
    if (const auto cells = value["cells"]) out.cells = reader.cells(cells);
    if (const auto components = value["components"]) {
        if (!components.is_object()) reader.problem(components, "`components` is an object, a member a component");
        else out.components = components.dump();
    }
    if (const auto settings = value["settings"]) {
        reader.only(settings, std::array<std::string_view, 3>{"hz", "gravity", "duration"}, "a world's settings");
        if (const auto hz = settings["hz"]) {
            const auto steps = hz.integer();
            if (!steps || *steps < 1 || *steps > 1000) reader.problem(hz, "`hz` is a whole number of steps a second, 1 … 1000 (60 or 120)");
            else out.settings.hz = static_cast<int>(*steps);
        }
        if (const auto gravity = settings["gravity"]) out.settings.gravity = reader.numbers<3>(gravity, "`gravity`").value_or(out.settings.gravity);
        if (const auto duration = settings["duration"]) out.settings.duration = reader.number(duration, 0.001, 3600, "`duration` (seconds)").value_or(out.settings.duration);
    }
    std::set<std::string, std::less<>> ids;
    for (const auto& node : value["entities"].items()) {
        Entity entity = reader.entity(node);
        if (!entity.id.empty() && !ids.insert(entity.id).second) reader.problem(node["id"], std::format("`{}` is another entity's id too", entity.id));
        out.entities.push_back(std::move(entity));
    }
    for (const auto& node : value["emitters"].items()) {
        static constexpr std::array<std::string_view, 10> known{"id", "at", "direction", "cone", "speed", "rate", "life", "size", "material", "kelvin"};
        EmitterSpec emitter;
        if (!node.is_object()) {
            reader.problem(node, "an emitter is an object with an `id`: {id, at, direction, cone, speed, rate, life, size, material, kelvin}");
            continue;
        }
        reader.only(node, known, "an emitter");
        emitter.id = node["id"].text().value_or("");
        if (emitter.id.empty()) reader.problem(node, "an emitter has an `id`");
        else if (!ids.insert(emitter.id).second) reader.problem(node["id"], std::format("`{}` is another entity's or emitter's id too", emitter.id));
        if (const auto at = node["at"]) emitter.at = reader.numbers<3>(at, "`at`").value_or(emitter.at);
        if (const auto direction = node["direction"]) {
            const auto read = reader.numbers<3>(direction, "`direction`");
            if (read && (*read)[0] == 0 && (*read)[1] == 0 && (*read)[2] == 0) reader.problem(direction, "`direction` is a way, not [0, 0, 0]");
            else if (read) emitter.direction = *read;
        }
        if (node["cone"]) emitter.cone = reader.number(node["cone"], 0, std::numbers::pi, "`cone` (radians either side)").value_or(emitter.cone);
        if (node["speed"]) emitter.speed = reader.number(node["speed"], 0, 1000, "`speed` (m/s)").value_or(emitter.speed);
        if (node["rate"]) emitter.rate = reader.number(node["rate"], 0, 10000, "`rate` (a second)").value_or(emitter.rate);
        if (node["life"]) emitter.life = reader.number(node["life"], 0.001, 3600, "`life` (seconds)").value_or(emitter.life);
        if (node["size"]) emitter.size = reader.number(node["size"], 0.001, 10, "`size` (m across)").value_or(emitter.size);
        if (const auto material = node["material"]; !material || !material.text() || material.text()->empty())
            reader.problem(material ? material : node, "an emitter's `material` is what its particles are: a material of meng.matter's table, by name");
        else
            emitter.material = *material.text();
        if (node["kelvin"]) emitter.kelvin = reader.number(node["kelvin"], 0, 100000, "`kelvin`");
        out.emitters.push_back(std::move(emitter));
    }
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return out;
}

namespace {

rigid3::Vec vec(const std::array<double, 3>& value) { return {static_cast<float>(value[0]), static_cast<float>(value[1]), static_cast<float>(value[2])}; }

}  // namespace

std::expected<Built, std::string> build(const WorldSpec& spec) {
    auto world = rigid3::World::make({.gravity = vec(spec.settings.gravity), .step = 1.0f / static_cast<float>(spec.settings.hz)});
    if (!world) return std::unexpected(std::format("the world does not start: {}", world.error().text));
    Built out{std::move(*world), {}, {}};
    for (const Entity& entity : spec.entities) {
        if (entity.character) {
            const double grow = std::max({entity.scale[0], entity.scale[1], entity.scale[2]});
            auto made = out.world.add(rigid3::CharacterDef{.at = vec(entity.at), .height = static_cast<float>(entity.character->height * entity.scale[1]),
                                                           .radius = static_cast<float>(entity.character->radius * grow)});
            if (!made) return std::unexpected(std::format("entity `{}`: {}", entity.id, made.error().text));
            out.characters.emplace_back(entity.id, *made);
            continue;
        }
        rigid3::Shape shape;
        switch (entity.shape.form) {
            case ShapeSpec::Form::box:
                shape = rigid3::Shape::box(vec({entity.shape.half[0] * entity.scale[0], entity.shape.half[1] * entity.scale[1], entity.shape.half[2] * entity.scale[2]}));
                break;
            case ShapeSpec::Form::sphere: shape = rigid3::Shape::sphere(static_cast<float>(entity.shape.radius * std::max({entity.scale[0], entity.scale[1], entity.scale[2]}))); break;
            case ShapeSpec::Form::capsule:
                shape = rigid3::Shape::capsule(static_cast<float>(entity.shape.half_height * entity.scale[1]),
                                               static_cast<float>(entity.shape.radius * std::max(entity.scale[0], entity.scale[2])));
                break;
        }
        const rigid3::Kind kind = entity.body == Body::fixed ? rigid3::Kind::fixed : entity.body == Body::kinematic ? rigid3::Kind::kinematic : rigid3::Kind::moving;
        const rigid3::BodyDef body{.kind = kind,
                                   .at = vec(entity.at),
                                   .turn = {static_cast<float>(entity.turn[0]), static_cast<float>(entity.turn[1]), static_cast<float>(entity.turn[2]), static_cast<float>(entity.turn[3])},
                                   .velocity = vec(entity.velocity),
                                   .spin = vec(entity.spin)};
        auto made = out.world.add(body, shape,
                                  {static_cast<float>(entity.material.density), static_cast<float>(entity.material.friction), static_cast<float>(entity.material.restitution)});
        if (!made) return std::unexpected(std::format("entity `{}`: {}", entity.id, made.error().text));
        out.bodies.emplace_back(entity.id, *made);
    }
    return out;
}

std::pair<std::string, std::array<double, 3>> extent_of(const Entity& entity) {
    const auto& scale = entity.scale;
    if (entity.character) {
        const double width = 2 * entity.character->radius * std::max(scale[0], scale[2]);
        return {"capsule", {width, entity.character->height * scale[1], width}};
    }
    switch (entity.shape.form) {
        case ShapeSpec::Form::box: return {"box", {2 * entity.shape.half[0] * scale[0], 2 * entity.shape.half[1] * scale[1], 2 * entity.shape.half[2] * scale[2]}};
        case ShapeSpec::Form::sphere: {
            const double across = 2 * entity.shape.radius * std::max({scale[0], scale[1], scale[2]});
            return {"sphere", {across, across, across}};
        }
        case ShapeSpec::Form::capsule: {
            const double across = 2 * entity.shape.radius * std::max(scale[0], scale[2]);
            return {"capsule", {across, 2 * entity.shape.half_height * scale[1] + across, across}};
        }
    }
    return {"box", {1, 1, 1}};
}

}  // namespace meng::dynamics::design
