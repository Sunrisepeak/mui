module omui.ui.viewport;

import std;
import omui.core;
import mlibs.geom;
import mlibs.math;
import mlibs.hash;

namespace omui::viewport {

namespace {

[[nodiscard]] std::optional<double> number_of(const Value* value) {
    if (!value || !value->is_number()) return std::nullopt;
    const double number = value->as_double();
    if (!std::isfinite(number)) return std::nullopt;
    return number;
}

// `count` numbers: a list of them.
[[nodiscard]] std::optional<std::array<double, 4>> numbers_of(const Value* value, std::size_t count) {
    const Value::List* list = value ? value->list() : nullptr;
    if (!list || list->size() != count) return std::nullopt;
    std::array<double, 4> out{};
    for (std::size_t index = 0; index < count; ++index) {
        const auto one = number_of(&(*list)[index]);
        if (!one) return std::nullopt;
        out[index] = *one;
    }
    return out;
}

[[nodiscard]] bool good_id(std::string_view id) { return !id.empty() && !id.contains('.') && !id.contains('/'); }

[[nodiscard]] std::string_view builtin_name(Builtin which) noexcept {
    switch (which) {
        case Builtin::box: return "box";
        case Builtin::sphere: return "sphere";
        case Builtin::cylinder: return "cylinder";
        case Builtin::plane: return "plane";
    }
    return "box";
}

}  // namespace

Value vec_value(Vec3 vector) {
    return Value(Value::List{Value(static_cast<double>(vector.x)), Value(static_cast<double>(vector.y)), Value(static_cast<double>(vector.z))});
}
Value vec_value(Vec3d vector) { return Value(Value::List{Value(vector.x), Value(vector.y), Value(vector.z)}); }
Value quat_value(Quat turn) {
    return Value(Value::List{Value(static_cast<double>(turn.x)), Value(static_cast<double>(turn.y)), Value(static_cast<double>(turn.z)), Value(static_cast<double>(turn.w))});
}
std::optional<Vec3> vec_of(const Value& value) noexcept {
    const auto three = numbers_of(&value, 3);
    if (!three) return std::nullopt;
    return Vec3{static_cast<float>((*three)[0]), static_cast<float>((*three)[1]), static_cast<float>((*three)[2])};
}
std::optional<Vec3d> place_of(const Value& value) noexcept {
    const auto three = numbers_of(&value, 3);
    return three ? std::optional(Vec3d{(*three)[0], (*three)[1], (*three)[2]}) : std::nullopt;
}
std::optional<Quat> quat_of(const Value& value) noexcept {
    const auto four = numbers_of(&value, 4);
    if (!four) return std::nullopt;
    const Quat turn{static_cast<float>((*four)[0]), static_cast<float>((*four)[1]), static_cast<float>((*four)[2]), static_cast<float>((*four)[3])};
    if (!(mlibs::math::dot(turn, turn) > 0)) return std::nullopt;
    return mlibs::math::normalized(turn);
}

const Object* Scene::find(std::string_view id) const noexcept {
    const auto at = std::ranges::find(objects, id, &Object::id);
    return at == objects.end() ? nullptr : &*at;
}
Object* Scene::find(std::string_view id) noexcept {
    const auto at = std::ranges::find(objects, id, &Object::id);
    return at == objects.end() ? nullptr : &*at;
}
std::string Scene::free_id(std::string_view base) const {
    const std::string wanted = good_id(base) ? std::string(base) : std::string("object");
    std::string id = wanted;
    for (int counter = 2; find(id); ++counter) id = std::format("{}-{}", wanted, counter);
    return id;
}

std::optional<std::string> parse_address(std::string_view text) {
    constexpr std::string_view prefix = "object.";
    if (text.starts_with(prefix) && good_id(text.substr(prefix.size()))) return std::string(text.substr(prefix.size()));
    return std::nullopt;
}
std::string address_of(std::string_view id) { return std::format("object.{}", id); }
std::optional<std::pair<std::string, std::string>> parse_part(std::string_view text) {
    const std::size_t slash = text.find('/');
    const auto id = slash == std::string_view::npos ? std::nullopt : parse_address(text.substr(0, slash));
    if (!id || slash + 1 == text.size()) return std::nullopt;
    return std::pair{*id, std::string(text.substr(slash + 1))};
}
std::optional<std::string> object_of(std::string_view text) {
    if (auto part = parse_part(text)) return std::move(part->first);
    return parse_address(text);
}
std::string address_of(std::string_view id, std::string_view part) { return part.empty() ? address_of(id) : std::format("object.{}/{}", id, part); }

double snapped(double value, double step) noexcept { return step > 0 ? std::round(value / step) * step : value; }

Mat4 matrix_of(const Object& object, Vec3d from) noexcept { return mlibs::math::Transform{mlibs::math::narrowed(object.position - from), object.rotation, object.scale}.matrix(); }

std::uint64_t instance_number(std::string_view id) noexcept {
    return (mlibs::hash::fnv1a(id) >> 1) | 1;  // never 0
}

std::expected<Scene, std::string> read(const Value& value, const Scene* before) {
    Scene out;
    if (value.is_null()) return out;
    const Value* objects = value.get("objects");
    const Value* lights = value.get("lights");
    if (!objects && !lights) return std::unexpected(std::string("a scene is { objects: [ … ], lights: [ … ] }"));
    const Value::List* list = objects ? objects->list() : nullptr;
    if (objects && !list) return std::unexpected(std::string("objects: a list of objects"));
    for (std::size_t index = 0; list && index < list->size(); ++index) {
        const Value& one = (*list)[index];
        const std::string where = std::format("objects[{}]", index);
        Object object;
        const Value* id = one.get("id");
        if (!id || id->type() != Value::Type::text) return std::unexpected(std::format("{}.id: a word (the object's address is `object.<id>`)", where));
        object.id = std::string(id->as_string());
        if (!good_id(object.id)) return std::unexpected(std::format("{}.id: `{}` is not a word without `.` or `/`", where, object.id));
        if (out.find(object.id)) return std::unexpected(std::format("{}.id: `{}` is the id of an earlier object", where, object.id));
        for (const Object& earlier : out.objects)
            if (instance_number(earlier.id) == instance_number(object.id)) return std::unexpected(std::format("{}.id: `{}` has the instance number of `{}`: name one of them differently", where, object.id, earlier.id));
        if (const Value* name = one.get("name")) object.name = std::string(name->as_string());
        if (const Value* mesh = one.get("mesh")) {
            if (mesh->type() == Value::Type::text) {
                const std::string_view name = mesh->as_string();
                bool known = false;
                for (const Builtin which : {Builtin::box, Builtin::sphere, Builtin::cylinder, Builtin::plane})
                    if (builtin_name(which) == name) object.builtin = which, known = true;
                if (!known) return std::unexpected(std::format("{}.mesh: `{}` is none of box, sphere, cylinder, plane (or the owner's mesh number)", where, name));
            } else if (const auto number = number_of(mesh); number && *number >= 0) {
                object.builtin.reset();
                object.mesh = static_cast<std::uint32_t>(*number);
            } else if (const Value* named = mesh->get("named"); named && named->type() == Value::Type::text) {
                object.builtin.reset();
                object.named = std::string(named->as_string());
            } else if (const Value* path = mesh->get("path"); path && path->type() == Value::Type::text) {
                Given given{.path = std::string(path->as_string())};
                if (const Value* parts = mesh->get("parts")) {
                    if (!parts->list()) return std::unexpected(std::format("{}.mesh.parts: a list of names, one for each edge of the path", where));
                    for (const Value& part : *parts->list()) given.parts.emplace_back(part.as_string());
                }
                if (const Value* thickness = mesh->get("thickness")) {
                    const auto number = number_of(thickness);
                    if (!number || *number < 0) return std::unexpected(std::format("{}.mesh.thickness: a number, 0 (flat) or above", where));
                    given.thickness = *number;
                }
                if (const Value* turned = mesh->get("turned")) {
                    if (turned->type() != Value::Type::boolean) return std::unexpected(std::format("{}.mesh.turned: true or false", where));
                    given.turned = turned->as_bool();
                    if (given.turned && given.thickness > 0) return std::unexpected(std::format("{}.mesh: a region is turned or has a thickness, not both", where));
                }
                const Object* was = before ? before->find(object.id) : nullptr;
                if (was && was->given && was->given->path == given.path && was->given->parts == given.parts && was->given->thickness == given.thickness && was->given->turned == given.turned) {
                    given.shape = was->given->shape;
                } else {
                    const auto region = mlibs::geom::region_of(given.path, given.parts);
                    if (!region) return std::unexpected(std::format("{}.mesh.path: {}", where, region.error()));
                    if (const auto right = mlibs::geom::check(*region); !right) return std::unexpected(std::format("{}.mesh.path: {}", where, right.error()));
                    if (region->contours.empty()) return std::unexpected(std::format("{}.mesh.path: it goes round nothing", where));
                    given.shape = given.turned ? mlibs::geom::turned(*region) : mlibs::geom::shape_of(*region, given.thickness);
                    if (const auto box = given.shape->bounds(); !(box.high.x > box.low.x)) return std::unexpected(std::format("{}.mesh.path: turned about the y axis, it lies on x ≥ 0", where));
                }
                object.builtin.reset();
                object.given = std::move(given);
            } else {
                return std::unexpected(std::format("{}.mesh: a name (box, sphere, cylinder, plane), {{ path, parts, thickness }}, {{ path, parts, turned }}, {{ named }}, or the owner's mesh number", where));
            }
        }
        if (const Value* material = one.get("material")) {
            const auto number = number_of(material);
            if (!number || *number < 0) return std::unexpected(std::format("{}.material: the owner's material number", where));
            object.material = static_cast<std::uint32_t>(*number);
        }
        if (const Value* colour = one.get("colour")) {
            const auto three = numbers_of(colour, 3);
            if (!three) return std::unexpected(std::format("{}.colour: three numbers, red, green and blue", where));
            object.colour = {static_cast<float>((*three)[0]), static_cast<float>((*three)[1]), static_cast<float>((*three)[2])};
        }
        if (const Value* position = one.get("position")) {
            const auto three = numbers_of(position, 3);
            if (!three) return std::unexpected(std::format("{}.position: three numbers", where));
            object.position = {(*three)[0], (*three)[1], (*three)[2]};
        }
        if (const Value* rotation = one.get("rotation")) {
            const auto four = numbers_of(rotation, 4);
            if (!four) return std::unexpected(std::format("{}.rotation: four numbers, a quaternion x, y, z, w", where));
            const Quat given{static_cast<float>((*four)[0]), static_cast<float>((*four)[1]), static_cast<float>((*four)[2]), static_cast<float>((*four)[3])};
            if (!(mlibs::math::dot(given, given) > 0)) return std::unexpected(std::format("{}.rotation: a quaternion of no length", where));
            object.rotation = mlibs::math::normalized(given);
        }
        if (const Value* scale = one.get("scale")) {
            const auto three = numbers_of(scale, 3);
            if (!three || (*three)[0] == 0 || (*three)[1] == 0 || (*three)[2] == 0) return std::unexpected(std::format("{}.scale: three numbers, none of them 0", where));
            object.scale = {static_cast<float>((*three)[0]), static_cast<float>((*three)[1]), static_cast<float>((*three)[2])};
        }
        if (const Value* locked = one.get("locked")) object.locked = locked->as_bool(false);
        if (const Value* hidden = one.get("hidden")) object.hidden = hidden->as_bool(false);
        out.objects.push_back(std::move(object));
    }
    const Value::List* light_list = lights ? lights->list() : nullptr;
    if (lights && !light_list) return std::unexpected(std::string("lights: a list of lights"));
    for (std::size_t index = 0; light_list && index < light_list->size(); ++index) {
        const Value& one = (*light_list)[index];
        const std::string where = std::format("lights[{}]", index);
        Light light;
        if (const Value* kind = one.get("kind")) light.kind = std::string(kind->as_string());
        if (light.kind != "sun" && light.kind != "point") return std::unexpected(std::format("{}.kind: `sun` or `point`", where));
        if (const Value* at = one.get("at")) {
            const auto place = place_of(*at);
            if (!place) return std::unexpected(std::format("{}.at: three numbers", where));
            light.at = *place;
        }
        for (const auto& [key, target] : {std::pair{"toward", &light.toward}, std::pair{"colour", &light.colour}}) {
            if (const Value* one_vector = one.get(key)) {
                const auto three = numbers_of(one_vector, 3);
                if (!three) return std::unexpected(std::format("{}.{}: three numbers", where, key));
                *target = {static_cast<float>((*three)[0]), static_cast<float>((*three)[1]), static_cast<float>((*three)[2])};
            }
        }
        if (const auto intensity = number_of(one.get("intensity"))) light.intensity = static_cast<float>(*intensity);
        if (const auto range = number_of(one.get("range"))) light.range = static_cast<float>(*range);
        out.lights.push_back(std::move(light));
    }
    return out;
}

Value write(const Scene& scene) {
    Value::List objects;
    for (const Object& object : scene.objects) {
        Value one;
        one.set("id", object.id);
        if (!object.name.empty()) one.set("name", object.name);
        if (object.builtin) one.set("mesh", std::string(builtin_name(*object.builtin)));
        else if (object.given) {
            Value::List parts;
            for (const std::string& part : object.given->parts) parts.emplace_back(part);
            Value mesh = Value{}.set("path", object.given->path).set("parts", Value(std::move(parts)));
            if (object.given->turned) mesh.set("turned", true);
            else mesh.set("thickness", object.given->thickness);
            one.set("mesh", std::move(mesh));
        } else if (!object.named.empty()) one.set("mesh", Value{}.set("named", object.named));
        else one.set("mesh", static_cast<double>(object.mesh));
        if (object.material) one.set("material", static_cast<double>(*object.material));
        else one.set("colour", vec_value(object.colour));
        one.set("position", vec_value(object.position));
        one.set("rotation", Value(Value::List{Value(static_cast<double>(object.rotation.x)), Value(static_cast<double>(object.rotation.y)),
                                              Value(static_cast<double>(object.rotation.z)), Value(static_cast<double>(object.rotation.w))}));
        one.set("scale", vec_value(object.scale));
        if (object.locked) one.set("locked", true);
        if (object.hidden) one.set("hidden", true);
        objects.push_back(std::move(one));
    }
    Value out;
    out.set("objects", Value(std::move(objects)));
    if (!scene.lights.empty()) {
        Value::List lights;
        for (const Light& light : scene.lights) {
            Value one;
            one.set("kind", light.kind);
            if (light.kind == "sun") one.set("toward", vec_value(light.toward));
            else one.set("at", vec_value(light.at)).set("range", static_cast<double>(light.range));
            one.set("colour", vec_value(light.colour)).set("intensity", static_cast<double>(light.intensity));
            lights.push_back(std::move(one));
        }
        out.set("lights", Value(std::move(lights)));
    }
    return out;
}

}  // namespace omui::viewport
