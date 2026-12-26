module omui.ui.viewport;

import std;
import omui.core;
import omui.view;
import mlibs.math;
import mrender.overlay;
import omui.ui.base;

namespace omui {

namespace {

using viewport::Object;
namespace math = mlibs::math;

[[nodiscard]] std::optional<double> number_of(const Value& value) {
    if (!value.is_number()) return std::nullopt;
    const double number = value.as_double();
    if (!std::isfinite(number)) return std::nullopt;
    return number;
}

}  // namespace

ActResult SceneViewport::edited(std::string what, std::string item, viewport::Scene after, std::string undo_action, Value undo_args) {
    model_ = std::move(after);
    problem_.clear();
    write_scene(viewport::write(model_));
    if (attached()) emit_edited(item, props.scene, what);  // its arguments by name: item, scene, what
    rebuild_world();
    changed_picture();
    return ActResult::done(Value(item)).undo_by(std::move(undo_action), std::move(undo_args));
}

ActResult SceneViewport::restore_by(std::string what, std::string item, viewport::Scene after) {
    Value before = viewport::write(model_);
    return edited(std::move(what), std::move(item), std::move(after), "set_scene", Value{}.set("scene", std::move(before)));
}

void SceneViewport::choose(std::string item) {
    if (props.selected == item) return;
    write_selected(std::move(item));
    changed();
}

// ── The edits ──

ActResult SceneViewport::put_transform(std::string_view id, const std::optional<math::Vec3d>& position, const std::optional<math::Quat>& rotation,
                                       const std::optional<math::Vec3>& scale, std::string what) {
    const Object* found = model_.find(id);
    if (!found) return ActResult::fail(std::format("there is no object `{}`", id));
    if (const std::string why = why_not(found); !why.empty()) return ActResult::fail(why);
    viewport::Scene after = model_;
    Object& object = *after.find(id);
    const Object before = object;
    if (position) object.position = *position;
    if (rotation) object.rotation = math::normalized(*rotation);
    if (scale) {
        if (scale->x == 0 || scale->y == 0 || scale->z == 0) return ActResult::fail("a size is three numbers, none of them 0");
        object.scale = *scale;
    }
    return edited(std::move(what), viewport::address_of(id), std::move(after), "set_transform",
                  Value{}.set("object", std::string(id)).set("position", viewport::vec_value(before.position)).set("rotation", viewport::quat_value(before.rotation)).set("scale", viewport::vec_value(before.scale)));
}

ActResult SceneViewport::select(ActContext&, const Value& item) {
    const std::string text(item.as_string());
    if (!text.empty()) {
        const auto part = viewport::parse_part(text);
        const auto id = part ? std::optional(part->first) : viewport::parse_address(text);
        const Object* object = id ? model_.find(*id) : nullptr;
        if (!object) return ActResult::fail(std::format("`{}` is no object: an object's address is `object.<id>`, a part's `object.<id>/<part>`", text));
        if (part) {
            const std::vector<std::string> parts = parts_of(*object);
            if (std::ranges::find(parts, part->second) == parts.end()) {
                std::string has;
                for (const std::string& name : parts) has += std::format("{}{}", has.empty() ? "" : ", ", name);
                return ActResult::fail(has.empty() ? std::format("`{}` has no parts with names", object->id) : std::format("`{}` has no part `{}`: it has {}", object->id, part->second, has));
            }
        }
    }
    const std::string before = props.selected;
    choose(text);
    return ActResult::done(Value(props.selected)).undo_by("select", Value{}.set("item", before));
}

ActResult SceneViewport::deselect(ActContext&) {
    const std::string before = props.selected;
    choose("");
    return ActResult::done().undo_by("select", Value{}.set("item", before));
}

ActResult SceneViewport::set_transform(ActContext&, const SetTransformArgs& args) {
    const std::string id(args.object.as_string());
    std::optional<math::Vec3d> position;
    std::optional<math::Vec3> scale;
    std::optional<math::Quat> rotation;
    if (!args.position.is_null()) {
        position = viewport::place_of(args.position);
        if (!position) return ActResult::fail("`position` is three numbers: [x, y, z]");
    }
    if (!args.rotation.is_null()) {
        rotation = viewport::quat_of(args.rotation);
        if (!rotation) return ActResult::fail("`rotation` is a quaternion, four numbers: [x, y, z, w]");
    }
    if (!args.scale.is_null()) {
        scale = viewport::vec_of(args.scale);
        if (!scale) return ActResult::fail("`scale` is three numbers: [x, y, z]");
    }
    // What it makes: the one thing it changes (a gesture's end, an agent's), or `set_transform` for several.
    const Object* object = model_.find(id);
    std::vector<std::string_view> changes;
    if (object && position && !(*position == object->position)) changes.push_back("move_object");
    if (object && rotation && !(math::normalized(*rotation) == object->rotation)) changes.push_back("rotate_object");
    if (object && scale && !(*scale == object->scale)) changes.push_back("scale_object");
    return put_transform(id, position, rotation, scale, changes.size() == 1 ? std::string(changes.front()) : std::string("set_transform"));
}

ActResult SceneViewport::move_object(ActContext&, const MoveObjectArgs& args) {
    const std::string id(args.object.as_string());
    const Object* object = model_.find(id);
    if (!object) return ActResult::fail(std::format("there is no object `{}`", id));
    const auto coordinate = [&](const Value& value, double fallback) { return number_of(value).value_or(fallback); };
    return put_transform(id, math::Vec3d{coordinate(args.x, object->position.x), coordinate(args.y, object->position.y), coordinate(args.z, object->position.z)}, std::nullopt, std::nullopt, "move_object");
}

ActResult SceneViewport::rotate_object(ActContext&, const RotateObjectArgs& args) {
    const std::string id(args.object.as_string());
    const Object* object = model_.find(id);
    if (!object) return ActResult::fail(std::format("there is no object `{}`", id));
    const std::string axis(args.axis.as_string());
    if (axis != "x" && axis != "y" && axis != "z") return ActResult::fail("`rotate_object` takes the axis `x`, `y` or `z` and the degrees: {\"object\": \"a\", \"axis\": \"y\", \"degrees\": 90}");
    const auto turn = number_of(args.degrees);
    if (!turn) return ActResult::fail("`rotate_object` takes the degrees as a number");
    const math::Vec3 about{axis == "x" ? 1.0f : 0.0f, axis == "y" ? 1.0f : 0.0f, axis == "z" ? 1.0f : 0.0f};
    return put_transform(id, std::nullopt, math::Quat::about(about, static_cast<float>(*turn * 3.14159265358979323846 / 180.0)) * object->rotation, std::nullopt, "rotate_object");
}

ActResult SceneViewport::scale_object(ActContext&, const ScaleObjectArgs& args) {
    const std::string id(args.object.as_string());
    const Object* object = model_.find(id);
    if (!object) return ActResult::fail(std::format("there is no object `{}`", id));
    const auto size = [&](const Value& value, float fallback) { return static_cast<float>(number_of(value).value_or(fallback)); };
    return put_transform(id, std::nullopt, std::nullopt, math::Vec3{size(args.x, object->scale.x), size(args.y, object->scale.y), size(args.z, object->scale.z)}, "scale_object");
}

ActResult SceneViewport::add_object(ActContext&, const Value& object) {
    if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
    auto read = viewport::read(Value{}.set("objects", Value(Value::List{object})));
    if (!read) return ActResult::fail(read.error());
    Object added = std::move(read->objects.front());
    viewport::Scene after = model_;
    added.id = after.free_id(added.id);
    const std::string id = added.id;
    after.objects.push_back(std::move(added));
    return restore_by("add_object", viewport::address_of(id), std::move(after));
}

ActResult SceneViewport::remove_object(ActContext&, const Value& object) {
    const std::string id(object.as_string());
    const Object* found = model_.find(id);
    if (!found) return ActResult::fail(std::format("there is no object `{}`", id));
    if (const std::string why = why_not(found); !why.empty()) return ActResult::fail(why);
    viewport::Scene after = model_;
    std::erase_if(after.objects, [&](const Object& one) { return one.id == id; });
    const std::string item = viewport::address_of(id);
    if (props.selected == item) write_selected("");
    return restore_by("remove_object", item, std::move(after));
}

ActResult SceneViewport::set_scene(ActContext&, const Value& scene) {
    if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
    auto read = viewport::read(scene, &model_);
    if (!read) return ActResult::fail(read.error());
    if (const auto held = viewport::object_of(props.selected); held && !read->find(*held)) write_selected("");
    return restore_by("set_scene", "", std::move(*read));
}

ActResult SceneViewport::drag_handle(ActContext&, const DragHandleArgs& args) {
    using ov = mrender::overlay::Handle;
    const Object* object = chosen();
    if (!object) return ActResult::fail("nothing is chosen: `select` an object first");
    if (const std::string why = why_not(object); !why.empty()) return ActResult::fail(why);
    const std::string name(args.handle.as_string());
    const auto handle = [&]() -> std::optional<ov> {
        for (const ov one : {ov::x, ov::y, ov::z, ov::xy, ov::yz, ov::zx, ov::free})
            if (mrender::overlay::text(one) == name) return one;
        return std::nullopt;
    }();
    if (!handle) return ActResult::fail(std::format("`{}` is no handle: x, y, z, xy, yz, zx or free", name));
    const bool plane = *handle == ov::xy || *handle == ov::yz || *handle == ov::zx;
    if (props.tool == "rotate" && (plane || *handle == ov::free)) return ActResult::fail("the turn tool has the rings `x`, `y` and `z`");
    if (props.tool == "scale" && plane) return ActResult::fail("the scale tool has `x`, `y`, `z` and `free`");
    const auto by = number_of(args.by);
    if (!by) return ActResult::fail(std::format("`drag_handle` takes `by`: {} (`then` for a plane's second direction)", props.tool == "rotate" ? "the degrees" : props.tool == "scale" ? "the factor" : "the distance"));
    const Object after = handled(*object, *handle, *by, number_of(args.then).value_or(0), false);
    return put_transform(object->id, after.position, after.rotation, after.scale,
                         props.tool == "rotate" ? "rotate_object" : props.tool == "scale" ? "scale_object" : "move_object");
}

ActResult SceneViewport::step(int direction) {
    if (model_.objects.empty()) return ActResult::fail("the scene has no objects");
    std::vector<std::string> order;
    for (const Object& object : model_.objects) order.push_back(viewport::address_of(object.id));
    const auto held = viewport::object_of(props.selected);
    const auto at = std::ranges::find(order, held ? viewport::address_of(*held) : std::string());
    std::ptrdiff_t next = at == order.end() ? (direction > 0 ? 0 : static_cast<std::ptrdiff_t>(order.size()) - 1) : (at - order.begin()) + direction;
    if (next < 0 || next >= static_cast<std::ptrdiff_t>(order.size())) return ActResult::fail("past the last object");
    const std::string before = props.selected;
    choose(order[static_cast<std::size_t>(next)]);
    return ActResult::done(Value(props.selected)).undo_by("select", Value{}.set("item", before));
}

ActResult SceneViewport::next_item(ActContext&) { return step(1); }
ActResult SceneViewport::previous_item(ActContext&) { return step(-1); }

ActResult SceneViewport::nudge(ActContext&, const NudgeArgs& args) {
    const Object* object = chosen();
    if (!object) return ActResult::fail("`select` an object to nudge it");
    const auto amount = [&](const Value& value) { return number_of(value).value_or(0); };
    return put_transform(object->id, object->position + math::Vec3d{amount(args.dx), amount(args.dy), amount(args.dz)}, std::nullopt, std::nullopt, "move_object");
}

// What takes a camera action back: the camera as it was.
namespace {
Value camera_of(double yaw, double pitch, double distance, math::Vec3d at) {
    return Value{}.set("yaw", yaw).set("pitch", pitch).set("distance", distance).set("x", at.x).set("y", at.y).set("z", at.z);
}
}  // namespace

ActResult SceneViewport::set_camera(ActContext&, const SetCameraArgs& args) {
    const Value before = camera_of(props.yaw, props.pitch, props.distance, target());
    const math::Vec3d at = target();
    write_camera(number_of(args.yaw).value_or(props.yaw), number_of(args.pitch).value_or(props.pitch), number_of(args.distance).value_or(props.distance),
                 {number_of(args.x).value_or(at.x), number_of(args.y).value_or(at.y), number_of(args.z).value_or(at.z)});
    return ActResult::done().undo_by("set_camera", before);
}

ActResult SceneViewport::orbit(ActContext&, const OrbitArgs& args) {
    const Value before = camera_of(props.yaw, props.pitch, props.distance, target());
    write_camera(props.yaw + number_of(args.yaw).value_or(0), props.pitch + number_of(args.pitch).value_or(0), props.distance, target());
    return ActResult::done().undo_by("set_camera", before);
}

ActResult SceneViewport::zoom_by(ActContext&, const Value& given) {
    const auto factor = number_of(given);
    if (!factor || *factor <= 0) return ActResult::fail("`zoom_by` takes a factor above 0: {\"factor\": 2}");
    const Value before = camera_of(props.yaw, props.pitch, props.distance, target());
    write_camera(props.yaw, props.pitch, props.distance / *factor, target());
    return ActResult::done().undo_by("set_camera", before);
}

ActResult SceneViewport::pan(ActContext&, const PanArgs& args) {
    const double dx = number_of(args.dx).value_or(0), dy = number_of(args.dy).value_or(0);
    const Value before = camera_of(props.yaw, props.pitch, props.distance, target());
    const Camera3 camera = camera_axes();
    write_camera(props.yaw, props.pitch, props.distance, target() + math::widened(camera.right) * dx + math::widened(camera.up) * dy);
    return ActResult::done().undo_by("set_camera", before);
}

ActResult SceneViewport::frame_selected(ActContext&) {
    const Object* object = chosen();
    const Value before = camera_of(props.yaw, props.pitch, props.distance, target());
    math::Vec3d at{};
    double size = 4;
    if (object) {
        at = object->position;
        size = static_cast<double>(std::max({std::abs(object->scale.x), std::abs(object->scale.y), std::abs(object->scale.z)})) * 1.2;  // however small it is
    } else if (!model_.objects.empty()) {
        math::Vec3d low = model_.objects.front().position, high = low;
        for (const Object& one : model_.objects) {
            low = {std::min(low.x, one.position.x), std::min(low.y, one.position.y), std::min(low.z, one.position.z)};
            high = {std::max(high.x, one.position.x), std::max(high.y, one.position.y), std::max(high.z, one.position.z)};
        }
        at = (low + high) * 0.5;
        const math::Vec3d across = high - low;
        size = std::max(2.0, std::sqrt(across.x * across.x + across.y * across.y + across.z * across.z) + 1.5);
    }
    // Far enough that a ball of `size` fills about two thirds of the view's height.
    const double half = std::tan(props.fov * 3.14159265358979323846 / 360.0);
    write_camera(props.yaw, props.pitch, size * 0.5 / (half * 0.66), at);
    return ActResult::done().undo_by("set_camera", before);
}

}  // namespace omui
