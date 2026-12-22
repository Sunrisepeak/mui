module omui.ui.viewport;

import std;
import omui.core;
import omui.view;
import mlibs.geom;
import mlibs.math;
import mrender.mesh;
import mrender.overlay;
import mrender.raster;
import omui.ui.base;

namespace omui {

namespace {

namespace ov = mrender::overlay;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using viewport::Object;
using Handle = ov::Handle;

constexpr float hit_reach = 7;
constexpr double pi = 3.14159265358979323846;

[[nodiscard]] double radians(double degrees) noexcept { return degrees * pi / 180.0; }
[[nodiscard]] double degrees(double radians_) noexcept { return radians_ * 180.0 / pi; }
[[nodiscard]] float distance_between(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }

// The four forms every scene may name: 1 across (a sphere's diameter, a cylinder's height and diameter, a plane's side).
[[nodiscard]] const std::shared_ptr<const geom::Shape>& form_of(viewport::Builtin which) {
    static const std::array forms{geom::shape_of(geom::Form::box), geom::shape_of(geom::Form::sphere), geom::shape_of(geom::Form::cylinder), geom::shape_of(geom::Form::sheet)};
    return forms[static_cast<std::size_t>(which) % forms.size()];
}

[[nodiscard]] std::size_t axis_index(Handle handle) noexcept {
    switch (handle) {
        case Handle::x: case Handle::yz: return 0;
        case Handle::y: case Handle::zx: return 1;
        default: return 2;
    }
}

// How near the eye may be to what it looks at, and how far: from a hundredth of a thousandth of a unit to ten million.
constexpr double nearest_away = 1e-5, farthest_away = 1e7;

// Where the eye is from the place it looks at.
[[nodiscard]] math::Vec3d eye_place(double yaw_degrees, double pitch_degrees, double distance) noexcept {
    const double yaw = radians(yaw_degrees), pitch = radians(std::clamp(pitch_degrees, -89.0, 89.0)), away = std::clamp(distance, nearest_away, farthest_away);
    return {math::det::cos(pitch) * math::det::sin(yaw) * away, math::det::sin(pitch) * away, math::det::cos(pitch) * math::det::cos(yaw) * away};
}

[[nodiscard]] math::Vec3 unit_axis(std::size_t index) noexcept { return {index == 0 ? 1.0f : 0.0f, index == 1 ? 1.0f : 0.0f, index == 2 ? 1.0f : 0.0f}; }

}  // namespace

void SceneViewport::use(const SceneViewportSource* source) {
    source_ = source;
    rebuild_world();
    changed_picture();
}

void SceneViewport::mounted() {
    if (number_ == 0)
        number_ = services().add_picture([this]() -> std::optional<mrender::raster::ImageView> {
            const int width = static_cast<int>(rendered_.width), height = static_cast<int>(rendered_.height);
            if (pixels_.empty() || width <= 0 || height <= 0) return std::nullopt;
            return mrender::raster::ImageView{pixels_.data(), width, height, width};
        });
    read();
}

void SceneViewport::prop_changed(SceneViewportProp p) {
    switch (p) {
        case SceneViewportProp::scene: read(); return;
        case SceneViewportProp::x: case SceneViewportProp::y: case SceneViewportProp::z:
            rebuild_world();  // the picture's middle is another place
            changed_picture();
            return;
        case SceneViewportProp::yaw: case SceneViewportProp::pitch: case SceneViewportProp::distance: case SceneViewportProp::fov: case SceneViewportProp::grid:
            changed_picture();
            return;
        default: changed(); return;
    }
}

void SceneViewport::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void SceneViewport::changed_picture() {
    ++revision_;
    number_ = Services::picture_changed(number_);
    device_number_ = Services::picture_changed(device_number_);
    changed();
}

void SceneViewport::read() {
    problem_.clear();
    drag_ = {};
    preview_ = {};
    auto scene = viewport::read(props.scene);
    if (!scene) {
        model_ = {};
        problem_ = std::move(scene.error());
    } else {
        model_ = std::move(*scene);
    }
    rebuild_world();
    changed_picture();
}

Size SceneViewport::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    drawn_ = {width.value_or(640), height.value_or(400)};
    return drawn_;
}

// ── The camera ──

mrender::scene::View SceneViewport::camera_view(Size size) const {
    const double away = std::clamp(props.distance, nearest_away, farthest_away);
    const math::Vec3 at{};  // the picture's middle is the place looked at
    const math::Vec3 eye = math::narrowed(eye_place(props.yaw, props.pitch, props.distance));
    const float aspect = size.height > 0 ? size.width / size.height : 1.0f;
    // What is nearer the eye than a thousandth of the way is not drawn; nothing is too far. The depth is 1 there and 0
    // without end: a float's figures are where a perspective wants them, at every distance alike.
    return {.view = math::look_at(eye, at, {0, 1, 0}), .projection = math::perspective_reversed(static_cast<float>(radians(std::clamp(props.fov, 5.0, 150.0))), aspect, static_cast<float>(away * 1e-3))};
}

SceneViewport::Camera3 SceneViewport::camera_axes() const {
    const auto view = camera_view(drawn_.width > 0 ? drawn_ : Size{640, 400});
    return {{view.view.at(0, 0), view.view.at(1, 0), view.view.at(2, 0)}, {view.view.at(0, 1), view.view.at(1, 1), view.view.at(2, 1)}};
}

std::optional<Point> SceneViewport::screen_of(math::Vec3d world) const {
    const auto at = ov::project(camera_view(drawn_), viewport_px(), math::narrowed(world - target()));
    if (!at.ahead) return std::nullopt;
    return Point{at.at.x / scale_, at.at.y / scale_};
}

void SceneViewport::write_camera(double yaw, double pitch, double distance, math::Vec3d at) {
    const bool elsewhere = !(at == target());
    write_yaw(yaw), write_pitch(std::clamp(pitch, -89.0, 89.0)), write_distance(std::clamp(distance, nearest_away, farthest_away));
    write_x(at.x), write_y(at.y), write_z(at.z);
    if (elsewhere) rebuild_world();  // the picture's middle is another place
    changed_picture();
}

// ── The world, and the picture of it ──

void SceneViewport::rebuild_world() {
    const viewport::Scene& shown = drag_.kind == Drag::Kind::handle ? preview_ : model_;
    world_ = {};
    ids_.clear();
    materials_.clear();
    if (source_) materials_.assign(source_->materials.begin(), source_->materials.end());
    const std::uint32_t owner_materials = static_cast<std::uint32_t>(materials_.size());
    for (const Object& object : shown.objects) {
        const geom::Shape* shape = shape_of(object);
        if (!shape) continue;  // one the owner did not give: nothing to draw
        mrender::scene::Instance instance;
        instance.id = viewport::instance_number(object.id);
        instance.hidden = object.hidden;
        instance.bounds = shape->bounds();  // its mesh, and that mesh's box, are the view's (`fit`)
        if (object.material && source_ && *object.material < owner_materials) {
            instance.material = *object.material;
        } else {
            instance.material = static_cast<std::uint32_t>(materials_.size());
            materials_.push_back({object.colour, {}, 0.85f, 0});
        }
        instance.world = viewport::matrix_of(object, target());
        (void)world_.add(instance);
        ids_[instance.id] = object.id;
    }
    std::uint64_t light = 1;
    const std::vector<viewport::Light> defaults{viewport::Light{}};
    for (const viewport::Light& given : shown.lights.empty() ? defaults : shown.lights) {
        mrender::scene::Light one;
        one.id = light++;
        one.kind = given.kind == "point" ? mrender::scene::LightKind::point : mrender::scene::LightKind::sun;
        one.colour = given.colour;
        one.intensity = given.intensity;
        one.toward = given.toward;
        one.at = math::narrowed(given.at - target());
        one.range = given.range;
        (void)world_.add(one);
    }
}

mrender::mesh::Options SceneViewport::options_of_frame() const {
    mrender::mesh::Options options;
    options.background = {0.10f, 0.11f, 0.14f};
    options.ambient = {0.30f, 0.30f, 0.34f};
    options.shadows = false;
    if (source_) options = source_->options;
    options.reversed_depth = true;
    return options;
}

std::shared_ptr<const geom::Shape> SceneViewport::kept_shape_of(const Object& object) const noexcept {
    if (object.builtin) return form_of(*object.builtin);
    return source_ && object.mesh < source_->shapes.size() ? source_->shapes[object.mesh] : nullptr;
}
const geom::Shape* SceneViewport::shape_of(const Object& object) const noexcept { return kept_shape_of(object).get(); }

// Each shape's mesh for this view, as the shape itself cuts it (`geom::Shape::drawn_for`): so near the shape that a tenth
// of a pixel would not show the difference. A function of the scene and the view alone.
void SceneViewport::fit(const mrender::scene::View& view, int height) const {
    const geom::Frustum seen = geom::Frustum::of(view.projection * view.view);
    const math::Vec3d eye = eye_place(props.yaw, props.pitch, props.distance);
    const double half = radians(std::clamp(props.fov, 5.0, 150.0)) * 0.5, pixels = height * 0.5 * math::det::cos(half) / math::det::sin(half);
    const viewport::Scene& shown = drag_.kind == Drag::Kind::handle ? preview_ : model_;
    std::erase_if(shown_, [&](const auto& one) { return shown.find(one.first) == nullptr; });
    std::vector<const Object*> drawn;
    std::unordered_map<const geom::Drawn*, std::uint32_t> places;  // the slots this picture draws from
    for (const Object& object : shown.objects) {
        auto shape = kept_shape_of(object);
        if (!shape || object.hidden) continue;
        const math::Vec3d middle = object.position - target();
        geom::Asked asked{.size = math::widened(object.scale), .turn = object.rotation, .eye = eye - middle, .pixels = pixels, .bounds = {}, .nearest = std::clamp(props.distance, nearest_away, farthest_away) * 1e-3};
        for (std::uint32_t side = 0; side < seen.count; ++side) {
            const geom::Plane& plane = seen.planes[side];
            const math::Vec3d inward = math::widened(plane.normal);
            asked.bounds.push_back({inward, static_cast<double>(plane.distance) + inward.x * middle.x + inward.y * middle.y + inward.z * middle.z});
        }
        Seen& kept = shown_[object.id];
        if (kept.shape != shape) kept = {.shape = std::move(shape), .drawn = nullptr};  // another shape: what the last one made is not its
        kept.drawn = kept.shape->drawn_for(asked, std::move(kept.drawn));
        drawn.push_back(&object);
        places.try_emplace(kept.drawn.get(), 0xffffffffu);
    }
    // A mesh drawn before stays in its slot; a new one takes a slot nothing is drawn from now, or one more.
    static const geom::ClusteredMesh nothing;
    for (std::size_t slot = 0; slot < slots_.size(); ++slot) {
        const auto found = places.find(slots_[slot].get());
        if (found != places.end()) found->second = static_cast<std::uint32_t>(slot);
        else slots_[slot] = nullptr;
    }
    std::size_t next = 0;
    for (const Object* object : drawn) {
        const auto& mesh = shown_.find(object->id)->second.drawn;
        std::uint32_t& place = places.find(mesh.get())->second;
        if (place != 0xffffffffu) continue;
        while (next < slots_.size() && slots_[next]) ++next;
        if (next == slots_.size()) slots_.emplace_back();
        slots_[next] = mesh, place = static_cast<std::uint32_t>(next);
    }
    while (!slots_.empty() && !slots_.back()) slots_.pop_back();
    meshes_.clear();
    for (const auto& one : slots_) meshes_.push_back(one ? &one->mesh : &nothing);
    for (const Object* object : drawn) {
        const geom::Drawn& mesh = *shown_.find(object->id)->second.drawn;
        const auto* standing = world_.find(viewport::instance_number(object->id));
        if (!standing) continue;
        mrender::scene::Instance instance = *standing;
        instance.mesh = places.find(&mesh)->second;
        instance.bounds = mesh.bounds;
        instance.world = mesh.own ? math::translation(math::narrowed(object->position - target() + mesh.middle)) : viewport::matrix_of(*object, target()) * math::translation(math::narrowed(mesh.middle));
        static_cast<void>(world_.set(instance));
        static_cast<void>(world_.move(instance.id, instance.world));
    }
}

std::pair<math::Mat4, geom::Box3> SceneViewport::box_of(const Object& object) const {
    const geom::Shape* shape = shape_of(object);
    return {viewport::matrix_of(object, target()), shape ? shape->bounds() : geom::Box3{}};
}

void SceneViewport::ensure_picture(mlibs::rhi::Device* device) const {
    const int width = std::clamp(static_cast<int>(std::lround(drawn_.width * scale_)), 1, 4096);
    const int height = std::clamp(static_cast<int>(std::lround(drawn_.height * scale_)), 1, 4096);
    const bool same_size = static_cast<int>(rendered_.width) == width && static_cast<int>(rendered_.height) == height;
    const bool by_device = wants_device(device);
    if (drawn_revision_ == revision_ && same_size && (by_device ? drawn_on_device() : (!pixels_.empty() && !drawn_on_device()))) return;
    rendered_ = {static_cast<float>(width), static_cast<float>(height)};
    fit(camera_view({static_cast<float>(width), static_cast<float>(height)}), height);
    if (mask_.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) mask_.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);
    if (by_device && draw_on_device(*device, width, height)) {
        drawn_revision_ = revision_;
        ++drawn_count_;
        return;
    }
    leave_device();
    targets_.resize(width, height);
    const mrender::scene::View view = camera_view({static_cast<float>(width), static_cast<float>(height)});
    mrender::scene::extract(world_, view, seen_);
    mrender::mesh::Assets assets;
    assets.meshes = meshes_;
    assets.materials = materials_;
    if (source_) assets.textures = source_->textures;
    // Four looks a pixel, as the device takes; one while something is dragged, five times sooner, and four again as it is let go.
    mrender::mesh::Options options = options_of_frame();
    options.samples = drag_.kind == Drag::Kind::none ? 4 : 1;
    pass_.draw(world_, seen_, view, assets, targets_, options);
    if (props.grid) ov::paint_grid(targets_.colour, width, height, view, grid_of_frame(), {.width = width, .height = height, .values = targets_.depth, .reversed = true});
    pixels_.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (std::size_t index = 0; index < pixels_.size(); ++index)
        pixels_[index] = {targets_.colour[index * 4], targets_.colour[index * 4 + 1], targets_.colour[index * 4 + 2], 255};
    drawn_revision_ = revision_;
    ++drawn_count_;
}

const Object* SceneViewport::chosen() const {
    const auto id = viewport::parse_address(props.selected);
    return id ? (drag_.kind == Drag::Kind::handle ? preview_ : model_).find(*id) : nullptr;
}

ov::Grid SceneViewport::grid_of_frame() const {
    ov::Grid grid = ov::grid_about(std::clamp(props.distance, nearest_away, farthest_away), target(), target());
    grid.width = scale_;
    return grid;
}

ov::Manipulator SceneViewport::manipulator_for(const Object& object) const {
    ov::Manipulator out;
    out.at = math::translation(math::narrowed(object.position - target()));
    if (props.space == "local" || props.tool == "scale") out.at = out.at * math::rotation(object.rotation);
    out.tool = props.tool == "rotate" ? ov::Tool::rotate : props.tool == "scale" ? ov::Tool::scale : ov::Tool::translate;
    out.local = props.space == "local" || props.tool == "scale";
    out.size = 96 * scale_;
    out.hovered = hovered_;
    out.active = drag_.kind == Drag::Kind::handle ? drag_.handle : Handle::none;
    return out;
}

std::uint64_t SceneViewport::instance_at(std::size_t pixel) const noexcept {
    if (drawn_on_device()) return device_instance_at(pixel);
    if (pixel >= targets_.ids.size()) return 0;
    const auto id = targets_.ids[pixel];
    return id.draw != mrender::mesh::none && id.draw < targets_.draws.size() ? targets_.draws[id.draw].id : 0;
}

std::optional<std::size_t> SceneViewport::pixel_at(Point local) const noexcept {
    if (rendered_.width <= 0 || (targets_.ids.empty() && !drawn_on_device())) return std::nullopt;
    const int x = static_cast<int>(std::floor(local.x * scale_)), y = static_cast<int>(std::floor(local.y * scale_));
    if (x < 0 || y < 0 || x >= static_cast<int>(rendered_.width) || y >= static_cast<int>(rendered_.height)) return std::nullopt;
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(rendered_.width) + static_cast<std::size_t>(x);
}

std::optional<std::string> SceneViewport::object_at(Point local) const {
    const auto pixel = pixel_at(local);
    const std::uint64_t number = pixel ? instance_at(*pixel) : 0;
    const auto found = number ? ids_.find(number) : ids_.end();
    if (found == ids_.end()) return std::nullopt;
    return found->second;
}

// The part where the pixel's ray first meets the object's mesh: the same way for the device's picture, which says who drew
// a pixel and not by which triangle, and the reference's. Asked at a click or by an agent, never in a frame.
std::optional<std::uint32_t> SceneViewport::part_at(Point local) const {
    const auto pixel = pixel_at(local);
    const auto id = object_at(local);
    const auto kept = id ? shown_.find(*id) : shown_.end();
    const auto* standing = id ? world_.find(viewport::instance_number(*id)) : nullptr;
    if (!pixel || kept == shown_.end() || !kept->second.drawn || !standing) return std::nullopt;
    // The middle of the pixel, as it was looked at.
    const auto across = static_cast<float>(*pixel % static_cast<std::size_t>(rendered_.width)) + 0.5f, down = static_cast<float>(*pixel / static_cast<std::size_t>(rendered_.width)) + 0.5f;
    const auto ray = ov::pointer_ray(camera_view({rendered_.width, rendered_.height}), {rendered_.width, rendered_.height}, {across, down});
    if (!ray) return std::nullopt;
    const geom::ClusteredMesh& drawn = kept->second.drawn->mesh;
    const auto corner = [&](std::uint32_t index) { return math::point(standing->world, drawn.mesh.positions[index]); };
    std::optional<std::uint32_t> part;
    float nearest = std::numeric_limits<float>::infinity();
    for (std::uint32_t triangle = 0; triangle < drawn.mesh.triangles(); ++triangle)
        if (const auto met = geom::meet(*ray, corner(drawn.mesh.indices[triangle * 3]), corner(drawn.mesh.indices[triangle * 3 + 1]), corner(drawn.mesh.indices[triangle * 3 + 2])); met && met->distance < nearest)
            nearest = met->distance, part = geom::part_of(drawn, triangle);
    return part;
}

Handle SceneViewport::handle_at(Point local) const {
    if (!props.handles || props.disabled) return Handle::none;
    const Object* object = chosen();
    if (!object || object->hidden) return Handle::none;
    const ov::Manipulator manipulator = manipulator_for(*object);
    ov::Gizmo gizmo;
    ov::layout(gizmo, manipulator, camera_view(drawn_), viewport_px());
    return ov::pick(gizmo, {local.x * scale_, local.y * scale_}, hit_reach * scale_);
}

std::optional<Point> SceneViewport::position_of(std::string_view address) const {
    if (const auto id = viewport::parse_address(address)) {
        const Object* object = model_.find(*id);
        return object ? screen_of(object->position) : std::nullopt;
    }
    if (address.starts_with("handle.")) {
        const Object* object = chosen();
        if (!object) return std::nullopt;
        ov::Gizmo gizmo;
        ov::layout(gizmo, manipulator_for(*object), camera_view(drawn_), viewport_px());
        for (const ov::Part& part : gizmo.parts)
            if (std::string(ov::text(part.handle)) == address.substr(7) && !part.points.empty()) {
                // A ring: a point on it; the rest: the middle of the points.
                if (part.closed && !part.filled && part.points.size() >= 8) {
                    // An eighth of the way round: on no other ring (the rings cross at the quarters).
                    const Point on = part.points[part.points.size() / 8];
                    return Point{on.x / scale_, on.y / scale_};
                }
                Point sum{0, 0};
                for (const Point& one : part.points) sum = {sum.x + one.x, sum.y + one.y};
                return Point{sum.x / static_cast<float>(part.points.size()) / scale_, sum.y / static_cast<float>(part.points.size()) / scale_};
            }
    }
    return std::nullopt;
}

Value SceneViewport::shown_at(Point local, Size) const {
    if (const Handle handle = handle_at(local); handle != Handle::none) {
        Value said;
        said.set("handle", std::string(ov::text(handle)));
        if (const Object* object = chosen()) said.set("object", object->id);
        return said;
    }
    if (const auto id = object_at(local)) {
        Value said;
        said.set("object", *id).set("instance", static_cast<double>(viewport::instance_number(*id)));
        const Object* object = (drag_.kind == Drag::Kind::handle ? preview_ : model_).find(*id);
        const geom::Shape* shape = object ? shape_of(*object) : nullptr;
        if (const auto part = part_at(local); part && shape)
            if (std::string name = shape->part_name(*part); !name.empty()) said.set("part", std::move(name));
        const auto depth = depth_values();
        if (const auto at = pixel_at(local); at && *at < depth.size()) said.set("depth", static_cast<double>(depth[*at]));
        return said;
    }
    return {};
}

// ── The picture ──

void SceneViewport::outline(mrender::DisplayList& out, const Object& object, const mrender::scene::View& view, Color colour, float width) const {
    const std::uint64_t number = viewport::instance_number(object.id);
    const ov::Viewport px{rendered_.width, rendered_.height};
    const int wide = static_cast<int>(rendered_.width), high = static_cast<int>(rendered_.height);
    // Only where the object can be: its box's corners on the picture, a margin about them (all of them in
    // front of the eye; else the whole picture). What the silhouette costs is the object's size.
    ov::Window window{0, 0, wide, high};
    const auto [stands, box] = box_of(object);
    {
        float low_x = 1e9f, low_y = 1e9f, high_x = -1e9f, high_y = -1e9f;
        bool ahead = !box.empty();
        for (std::size_t corner = 0; corner < 8 && ahead; ++corner) {
            const auto at = ov::project(view, px, math::point(stands, {(corner & 1) ? box.high.x : box.low.x, (corner & 2) ? box.high.y : box.low.y, (corner & 4) ? box.high.z : box.low.z}));
            ahead = at.ahead;
            low_x = std::min(low_x, at.at.x), low_y = std::min(low_y, at.at.y), high_x = std::max(high_x, at.at.x), high_y = std::max(high_y, at.at.y);
        }
        if (ahead) {
            const int x0 = std::clamp(static_cast<int>(std::floor(low_x)) - 3, 0, wide), y0 = std::clamp(static_cast<int>(std::floor(low_y)) - 3, 0, high);
            const int x1 = std::clamp(static_cast<int>(std::ceil(high_x)) + 3, 0, wide), y1 = std::clamp(static_cast<int>(std::ceil(high_y)) + 3, 0, high);
            window = {x0, y0, x1 - x0, y1 - y0};
        }
    }
    const std::size_t row_pixels = static_cast<std::size_t>(wide);
    const auto marks = [&](std::uint8_t value) {
        for (int y = window.y; y < window.y + window.height; ++y)
            for (int x = window.x; x < window.x + window.width; ++x) {
                const std::size_t index = static_cast<std::size_t>(y) * row_pixels + static_cast<std::size_t>(x);
                if (value == 0) mask_[index] = 0;
                else if (instance_at(index) == number) mask_[index] = 1;
            }
    };
    marks(1);
    ov::outline_mask(out, wide, high, mask_, colour, width, ov::outline_node(number), window);
    marks(0);
}

void SceneViewport::paint(PaintContext& ctx) const {
    drawn_ = ctx.size;
    scale_ = std::max(1.0f, ctx.services.pixel_scale());
    ensure_picture(ctx.services.device());
    const Theme& theme = ctx.theme;
    auto& out = ctx.list;
    const Rect whole{0, 0, ctx.size.width, ctx.size.height};
    out.fill_rect(whole, mrender::Paint::solid(theme.color("surface_variant")));
    if (drawn_on_device()) {
        // Shown where it was drawn: nothing copied, nothing read back.
        if (device_number_ == 0) device_number_ = ctx.services.add_device_picture([this]() { return device_picture(); });
        if (device_number_ != 0) out.external_texture(device_number_, whole, 1, mrender::Sampling::linear);
    } else if (number_ != 0) {
        out.external_texture(number_, whole, 1, mrender::Sampling::linear);
    }
    out.push_clip(whole);
    out.push_transform(mlibs::geom::Affine::scale(1.0f / scale_, 1.0f / scale_));
    const mrender::scene::View view = camera_view({rendered_.width, rendered_.height});
    const ov::Viewport px{rendered_.width, rendered_.height};
    const ov::Depth depth = depth_of_picture();
    // The grid is in the picture (the pass over it: `mrender.overlay`'s `paint_grid`, on the device `mrender.overlay.gpu`'s),
    // hidden by the depth where it was drawn; its part is here for the references of the node's parts.
    if (props.grid) ctx.part({.role = "grid", .reference = "grid", .allocation = whole}, [] {});
    const Object* object = chosen();
    // What a click would choose, in a fainter line than what is chosen.
    if (const Object* under = pointed_.empty() || drag_.kind != Drag::Kind::none ? nullptr : model_.find(pointed_); under && under != object && !under->hidden)
        ctx.part({.role = "outline", .id = "pointed", .reference = under->id, .allocation = whole}, [&] { outline(out, *under, view, theme.color("accent").with_alpha(0.6f), 1.5f * scale_); });
    if (object && !object->hidden) {
        // The silhouette of what was drawn there, in the accent; the box round it, fainter, and dimmer behind a surface.
        const Color accent = theme.color("accent");
        ctx.part({.role = "outline", .id = props.selected, .reference = object->id, .allocation = whole}, [&] {
            outline(out, *object, view, accent, 2 * scale_);
            const auto [stands, box] = box_of(*object);
            if (!box.empty()) ov::outline_box(out, view, px, stands, box, {.colour = accent.with_alpha(0.7f), .width = scale_, .behind = 0.25f}, depth);
        });
        if (props.handles && !props.disabled) {
            ctx.part({.role = "handle", .id = props.selected, .reference = object->id, .allocation = whole}, [&] {
                manipulator_ = manipulator_for(*object);
                ov::layout(gizmo_, manipulator_, view, px);
                ov::draw(out, gizmo_, manipulator_);
            });
        }
    }
    out.pop_transform();
    out.pop_clip();
    if (ctx.state.focus_visible) parts::focus_ring(ctx, whole, CornerRadii::all(6));
}

// ── Pointer and keys ──

namespace {

[[nodiscard]] bool primary(const Modifiers& mods) { return mods.has(primary_modifier()); }

}  // namespace

std::optional<SceneViewport::Reading> SceneViewport::read_handle(Handle handle, const ov::Gizmo& gizmo, const geom::Ray& ray) const {
    const Camera3 camera = camera_axes();
    const auto plane = [&](math::Vec3 first, math::Vec3 second) -> std::optional<Reading> {
        const auto hit = geom::on_plane(ray, gizmo.origin, first, second);
        if (!hit) return std::nullopt;
        return Reading{hit->first, hit->second};
    };
    if (handle == Handle::free) {
        const auto hit = plane(camera.right, camera.up);
        if (!hit) return std::nullopt;
        if (props.tool == "scale") return Reading{std::hypot(hit->first, hit->second), 0};
        return hit;
    }
    const std::size_t index = axis_index(handle);
    if (props.tool == "rotate") {
        const auto hit = plane(gizmo.axes[(index + 1) % 3], gizmo.axes[(index + 2) % 3]);
        if (!hit) return std::nullopt;
        return Reading{std::atan2(hit->second, hit->first), 0};
    }
    if (handle == Handle::xy) return plane(gizmo.axes[0], gizmo.axes[1]);
    if (handle == Handle::yz) return plane(gizmo.axes[1], gizmo.axes[2]);
    if (handle == Handle::zx) return plane(gizmo.axes[2], gizmo.axes[0]);
    const auto hit = geom::on_axis(ray, gizmo.origin, gizmo.axes[index]);
    if (!hit) return std::nullopt;
    return Reading{hit->along, 0};
}

Object SceneViewport::handled(const Object& start, Handle handle, double by, double then, bool snapped) const {
    Object out = start;
    const Camera3 camera = camera_axes();
    const bool local = props.space == "local" || props.tool == "scale";
    std::array<math::Vec3, 3> axes;
    for (std::size_t index = 0; index < 3; ++index) axes[index] = local ? math::rotate(start.rotation, unit_axis(index)) : unit_axis(index);
    const auto along = [&](double value, double step) { return snapped ? viewport::snapped(value, step) : value; };
    if (props.tool == "rotate") {
        if (handle == Handle::x || handle == Handle::y || handle == Handle::z) {
            const double turn = along(by, props.snap_angle);
            out.rotation = math::normalized(math::Quat::about(axes[axis_index(handle)], static_cast<float>(radians(turn))) * start.rotation);
        }
        return out;
    }
    if (props.tool == "scale") {
        const double factor = std::max(along(by, props.snap_scale), 0.01);
        if (handle == Handle::free) out.scale = start.scale * static_cast<float>(factor);
        else if (handle == Handle::x || handle == Handle::y || handle == Handle::z) {
            const std::size_t index = axis_index(handle);
            (index == 0 ? out.scale.x : index == 1 ? out.scale.y : out.scale.z) *= static_cast<float>(factor);
        }
        return out;
    }
    const double first = along(by, props.snap), second = along(then, props.snap);
    const auto moved = [&](math::Vec3 one, math::Vec3 other) { return start.position + math::widened(one) * first + math::widened(other) * second; };
    switch (handle) {
        case Handle::x: case Handle::y: case Handle::z: out.position = start.position + math::widened(axes[axis_index(handle)]) * first; break;
        case Handle::xy: out.position = moved(axes[0], axes[1]); break;
        case Handle::yz: out.position = moved(axes[1], axes[2]); break;
        case Handle::zx: out.position = moved(axes[2], axes[0]); break;
        case Handle::free: out.position = moved(camera.right, camera.up); break;
        case Handle::none: break;
    }
    return out;
}

bool SceneViewport::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* key = std::get_if<KeyEvent>(&e); key && key->kind == KeyKind::down) {
        const bool plain = !key->mods.has(Modifier::ctrl) && !key->mods.has(Modifier::alt) && !key->mods.has(Modifier::meta);
        if (key->key == omui::Key::tab && plain) {
            if (!step(key->mods.has(Modifier::shift) ? -1 : 1).ok) return false;
            ctx.handled = true;
            return true;
        }
        if (!plain) return false;
        const auto tool = [&](std::string_view name) {
            if (props.tool != name) write_tool(std::string(name)), changed();
            ctx.handled = true;
            return true;
        };
        if (key->key == omui::Key::w) return tool("translate");
        if (key->key == omui::Key::e) return tool("rotate");
        if (key->key == omui::Key::r) return tool("scale");
        double dx = 0, dy = 0, dz = 0;
        const double amount = (props.snap > 0 ? props.snap : 0.25) * (key->mods.has(Modifier::shift) ? 4 : 1);
        switch (key->key) {
            case omui::Key::left: dx = -amount; break;
            case omui::Key::right: dx = amount; break;
            case omui::Key::up: dz = -amount; break;
            case omui::Key::down: dz = amount; break;
            case omui::Key::page_up: dy = amount; break;
            case omui::Key::page_down: dy = -amount; break;
            default: return false;
        }
        if (!chosen()) return false;
        (void)services().perform(node(), "nudge", Value{}.set("dx", dx).set("dy", dy).set("dz", dz));  // as the person: into the history
        ctx.handled = true;
        return true;
    }
    if (const auto* wheel = std::get_if<WheelEvent>(&e)) {
        write_camera(props.yaw, props.pitch, props.distance * std::pow(1.0015, -static_cast<double>(wheel->delta.y)), target());
        ctx.handled = true;
        return true;
    }
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer) return false;
    const Point at = ctx.local;
    const bool editable = !props.disabled;
    if (pointer->kind == PointerKind::down) {
        services().focus(node());
        drag_ = {};
        drag_.from = drag_.at = at;
        drag_.yaw = props.yaw, drag_.pitch = props.pitch, drag_.target = target();
        const bool panning = pointer->button == MouseButton::right || pointer->button == MouseButton::middle || pointer->mods.has(Modifier::shift);
        if (pointer->button == MouseButton::left && !panning) {
            const Handle found = handle_at(at);
            const Object* object = chosen();
            if (found != Handle::none && object && editable && !object->locked) {
                ov::Gizmo gizmo;
                ov::layout(gizmo, manipulator_for(*object), camera_view(drawn_), viewport_px());
                const auto ray = ov::pointer_ray(camera_view(drawn_), viewport_px(), {at.x * scale_, at.y * scale_});
                const auto reading = ray ? read_handle(found, gizmo, *ray) : std::nullopt;
                if (reading) {
                    drag_.kind = Drag::Kind::handle;
                    drag_.handle = found;
                    drag_.object = object->id;
                    drag_.start = *object;
                    drag_.gizmo = std::move(gizmo);
                    drag_.pressed = drag_.last = *reading;
                    drag_.what = props.tool == "rotate" ? "rotate_object" : props.tool == "scale" ? "scale_object" : "move_object";
                    preview_ = model_;
                    services().capture_pointer(node());
                    changed();
                    ctx.handled = true;
                    return true;
                }
            }
            const auto picked = object_at(at);
            choose(picked ? viewport::address_of(*picked) : std::string());
            if (attached()) emit_picked(picked ? viewport::address_of(*picked) : std::string());
            if (!picked) {
                drag_.kind = Drag::Kind::orbit;
                services().capture_pointer(node());
            }
        } else if (pointer->button == MouseButton::left || panning) {
            drag_.kind = Drag::Kind::pan;
            services().capture_pointer(node());
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if (pointer->kind == PointerKind::leave && !pointed_.empty()) {
        pointed_.clear();
        changed();
    }
    if (pointer->kind == PointerKind::move) {
        if (drag_.kind == Drag::Kind::none) {
            const Handle over = handle_at(at);
            std::string under = over == Handle::none && !props.disabled ? object_at(at).value_or("") : "";
            if (over != hovered_ || under != pointed_) {
                hovered_ = over, pointed_ = std::move(under);
                changed();
            }
            return false;
        }
        drag_.at = at;
        const Point moved{at.x - drag_.from.x, at.y - drag_.from.y};
        if (drag_.kind == Drag::Kind::orbit) {
            write_camera(drag_.yaw - moved.x * 0.4, drag_.pitch + moved.y * 0.4, props.distance, target());
        } else if (drag_.kind == Drag::Kind::pan) {
            const Camera3 camera = camera_axes();
            const double per_pixel = 2.0 * props.distance * std::tan(radians(props.fov) / 2) / std::max(1.0f, drawn_.height);
            const math::Vec3d shifted = drag_.target - math::widened(camera.right) * (moved.x * per_pixel) + math::widened(camera.up) * (moved.y * per_pixel);
            write_camera(props.yaw, props.pitch, props.distance, shifted);
        } else {
            const auto ray = ov::pointer_ray(camera_view(drawn_), viewport_px(), {at.x * scale_, at.y * scale_});
            if (const auto reading = ray ? read_handle(drag_.handle, drag_.gizmo, *ray) : std::nullopt) drag_.last = *reading;  // a refusal keeps the last place
            if (props.tool == "rotate") {
                double turn = drag_.last.first - drag_.pressed.first;
                while (turn > pi) turn -= 2 * pi;
                while (turn < -pi) turn += 2 * pi;
                drag_.by = degrees(turn), drag_.then = 0;
            } else if (props.tool == "scale") {
                drag_.by = std::abs(drag_.pressed.first) > 1e-4 ? drag_.last.first / drag_.pressed.first : 1.0, drag_.then = 0;
            } else {
                drag_.by = drag_.last.first - drag_.pressed.first, drag_.then = drag_.last.second - drag_.pressed.second;
            }
            const bool snapped = !primary(pointer->mods);
            preview_ = model_;
            if (Object* moving = preview_.find(drag_.object)) *moving = handled(drag_.start, drag_.handle, drag_.by, drag_.then, snapped);
            drag_.moved = drag_.moved || distance_between(at, drag_.from) >= 3;
            rebuild_world();
            if (attached()) emit_changing(viewport::address_of(drag_.object), drag_.what);
            changed_picture();
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if ((pointer->kind == PointerKind::up || pointer->kind == PointerKind::cancel) && drag_.kind != Drag::Kind::none) {
        const Drag done = std::exchange(drag_, {});
        if (!drawn_on_device()) ++revision_;  // looked at once a pixel while it was held: again, four times
        services().release_pointer();
        if (done.kind == Drag::Kind::orbit && pointer->kind == PointerKind::up && distance_between(at, done.from) < 3 && chosen()) choose("");
        if (done.kind == Drag::Kind::handle) {
            const Object* moved = preview_.find(done.object);
            // The gesture's edit made as the person's action: one entry of the history, as a key's or an agent's is.
            if (pointer->kind == PointerKind::up && done.moved && moved) {
                const Object edited = *moved;
                preview_ = {};
                rebuild_world();
                (void)services().perform(node(), "set_transform",
                                         Value{}.set("object", done.object).set("position", viewport::vec_value(edited.position)).set("rotation", viewport::quat_value(edited.rotation)).set("scale", viewport::vec_value(edited.scale)));
            }
            preview_ = {};
            rebuild_world();
            changed_picture();
        }
        changed();
        ctx.handled = true;
        return true;
    }
    return false;
}

// ── What a reader is told ──

std::string SceneViewport::why_not(const Object* object) const {
    if (props.disabled) return "the viewport is disabled: it shows the scene and takes no edit";
    if (object && object->locked) return std::format("object `{}` is locked: unlock it (`locked`: false in `scene`) to edit it", object->id);
    return {};
}

void SceneViewport::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.description = !problem_.empty() ? problem_ : std::format("{} objects; {} chosen; tool {}; the camera {:.1f}, {:.1f} degrees, {:.2f} away", model_.objects.size(),
                                                                  props.selected.empty() ? "none" : props.selected, props.tool, props.yaw, props.pitch, props.distance);
    node.value = viewport::write(model_);
    if (props.disabled) node.states.set(State::disabled, true);
}

std::vector<spec::SemanticNode> SceneViewport::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (const Object& object : model_.objects)
        if (auto one = virtual_item(path, viewport::address_of(object.id))) out.push_back(std::move(*one));
    if (const Object* object = chosen(); object && props.handles && !object->hidden)
        for (const std::string_view name : {"x", "y", "z", "xy", "yz", "zx", "free"}) {
            if (props.tool != "translate" && name.size() == 2) continue;
            if (props.tool == "rotate" && name == "free") continue;
            if (auto one = virtual_item(path, std::format("handle.{}", name))) out.push_back(std::move(*one));
        }
    return out;
}

std::optional<spec::SemanticNode> SceneViewport::virtual_item(std::string_view path, std::string_view key) const {
    const Rect box = attached() ? services().bounds(this->node()) : Rect{};
    spec::SemanticNode item;
    item.id = std::format("{}/{}", path, key);
    auto act = [&](std::string name, std::vector<std::pair<std::string, std::string>> args = {}) { item.actions.push_back({std::move(name), Effect::reversible, {}, {}, std::move(args)}); };
    if (const auto id = viewport::parse_address(key)) {
        const Object* object = model_.find(*id);
        if (!object) return std::nullopt;
        item.role = Role::group;
        item.name = object->name.empty() ? object->id : object->name;
        item.description = std::format("{}{}; at {:.3g}, {:.3g}, {:.3g}", object->builtin ? "a form" : "the owner's shape", object->hidden ? ", hidden" : "", object->position.x, object->position.y, object->position.z);
        item.states.set(State::selected, props.selected == key);
        if (const auto at = position_of(key)) item.bounds = spec::Rect{box.x + at->x - 10, box.y + at->y - 10, 20, 20};
        if (props.disabled) item.states.set(State::disabled, true);
        act("select");
        if (!props.disabled && !object->locked) {
            act("move_to", {{"x", "f64"}, {"y", "f64"}, {"z", "f64"}});
            act("nudge", {{"dx", "f64"}, {"dy", "f64"}, {"dz", "f64"}});
            act("remove");
        }
        return item;
    }
    if (key.starts_with("handle.")) {
        const Object* object = chosen();
        if (!object || !props.handles) return std::nullopt;
        const std::string name(key.substr(7));
        item.role = Role::button;
        const std::string what = props.tool == "rotate" ? "turn about" : props.tool == "scale" ? "scale along" : "move along";
        item.name = name == "free" ? (props.tool == "scale" ? "scale evenly" : "move in the view") : std::format("{} {}", what, name);
        item.description = std::format("a handle of `{}`: `drag` takes it by a {} ({})", object->id, props.tool == "rotate" ? "number of degrees" : props.tool == "scale" ? "factor" : "distance",
                                       name.size() == 2 ? "and then along the second direction" : "one number");
        item.states.set(State::selected, hovered_ != Handle::none && std::string(ov::text(hovered_)) == name);
        if (const auto at = position_of(key)) item.bounds = spec::Rect{box.x + at->x - 8, box.y + at->y - 8, 16, 16};
        if (props.disabled || object->locked) item.states.set(State::disabled, true);
        else act("drag", name.size() == 2 ? std::vector<std::pair<std::string, std::string>>{{"by", "f64"}, {"then", "f64"}} : std::vector<std::pair<std::string, std::string>>{{"by", "f64"}});
        return item;
    }
    return std::nullopt;
}

ActResult SceneViewport::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    // What takes an item's action back is the node's own action (the history performs it on the item it was done to,
    // which may be gone: an object taken out comes back by `set_scene`).
    if (action == "set_transform" || action == "set_scene" || action == "set_camera" || (action == "select" && ctx.args.get("item"))) return act(ctx, action);
    if (!virtual_item({}, key)) return ActResult::fail(std::format("there is no item `{}`", key));
    const auto number = [&](std::string_view name) -> std::optional<double> {
        const Value* value = ctx.args.get(name);
        return value && value->is_number() ? std::optional<double>(value->as_double()) : std::nullopt;
    };
    if (const auto id = viewport::parse_address(key)) {
        const Object& object = *model_.find(*id);
        if (action == "select") return select(ctx, Value(std::string(key)));
        if (action == "remove") return remove_object(ctx, Value(*id));
        if (action == "move_to") return put_transform(*id, math::Vec3d{number("x").value_or(object.position.x), number("y").value_or(object.position.y), number("z").value_or(object.position.z)}, std::nullopt, std::nullopt, "move_object");
        if (action == "nudge")
            return put_transform(*id, object.position + math::Vec3d{number("dx").value_or(0), number("dy").value_or(0), number("dz").value_or(0)}, std::nullopt, std::nullopt, "move_object");
        return ActResult::fail(std::format("`{}` is no action of an object (select, move_to, nudge, remove)", action));
    }
    if (action != "drag") return ActResult::fail(std::format("`{}` is no action of a handle (drag)", action));
    DragHandleArgs args;
    args.handle = Value(std::string(key.substr(7)));
    args.by = Value(number("by").value_or(0));
    args.then = Value(number("then").value_or(0));
    return drag_handle(ctx, args);
}

void register_scene_viewport() { register_type(component_type<SceneViewport>()); }

}  // namespace omui
