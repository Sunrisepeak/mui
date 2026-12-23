module showcase.quay.picture;

import std;
import mlibs.math;
import mlibs.geom;

namespace quay::picture {

namespace {

namespace math = mlibs::math;
namespace geom = mlibs::geom;
namespace det = mlibs::math::det;
namespace skeleton = hanim::skeleton;
using math::Quat;

constexpr double pi = 3.14159265358979323846;
// The meshes, by number.
constexpr std::uint32_t box_mesh = 0, ball_mesh = 1, post_mesh = 2, sea_mesh = 3, gun_mesh = 4, container_mesh = 5, first_body = 6;  // Picture::first_body_ too
// The materials, by number.
enum Material : std::uint32_t {
    wet_quay, concrete, rust_red, steel_blue, sea_green, ochre, dull_grey, wood, iron, warden_rust, warm_globe, cold_globe, eye_patrol, eye_search, eye_chase, beacon_glass, gun_metal,
    flash, stone, sea, scorch, hole, searchlight, searchlight_out, fuse_off, fuse_on, materials_count
};
constexpr std::array<Material, 5> paints{rust_red, steel_blue, sea_green, ochre, dull_grey};
// The warden's joints.
enum Joint : std::uint16_t { hips, spine, head, leg_left, leg_right, arm_left, arm_right };

// Lamps on posts about the quay (the picture's: the game has no lamps), warm or cold, and the floodlight.
struct Lamp {
    float x, z;
    bool  warm;
};
constexpr std::array<Lamp, 5> lamps{{{-24, 12.4f, true}, {-8, -12.4f, false}, {8, 12.4f, true}, {24, -12.4f, true}, {31, 2.8f, false}}};
constexpr float lamp_height = 5;
// Where a level has searchlights, the two cold lamps are out (the lights stay eight: what a device lights by).
constexpr bool out_for_lookouts(std::size_t lamp) noexcept { return lamp == 1 || lamp == 4; }
constexpr scene::Id searchlight_light = 40;  // + its place
constexpr float mast = 2;                    // a searchlight's mast over its container

math::Mat4 placed(math::Vec3 at, math::Vec3 size, Quat turn = {}) { return math::Transform{at, turn, size}.matrix(); }
// An instance as it is now: what it is (`set` keeps where it was) and where (`move`).
void put(scene::Scene& world, const scene::Instance& instance) {
    (void)world.set(instance);
    (void)world.move(instance.id, instance.world);
}
// The turn that takes the way up (0, 1, 0) to `normal`.
Quat up_to(math::Vec3 normal) {
    const math::Vec3 axis{normal.z, 0, -normal.x};  // up × normal
    const float across = math::length(axis);
    if (across < 1e-6f) return normal.y >= 0 ? Quat{} : Quat::about({1, 0, 0}, static_cast<float>(pi));
    return Quat::about(axis * (1 / across), static_cast<float>(det::atan2(static_cast<double>(across), static_cast<double>(normal.y))));
}
// A number in [0, 1) from a drop's number and a key: the same everywhere.
float unit(std::uint64_t number, std::uint64_t key) noexcept { return static_cast<float>(math::unit24(math::mix64(math::mix64(number) ^ key))); }
// `value` brought into [low, low + span), as a tiling repeats it.
float wrapped(float value, float low, float span) noexcept {
    const float into = std::fmod(value - low, span);
    return low + (into < 0 ? into + span : into);
}
// The rain: a box of it that goes with the eye, each drop fixed in the world as the box moves (it repeats every
// `rain_across` m), falling `fall` m/s from `rain_top` to the ground.
constexpr float rain_across = 40, rain_top = 16, rain_bottom = -1.5f, fall = 9, drop_size = 0.6f, slant = 0.1f;  // radians the wind leans it
constexpr std::uint64_t splash_steps = 10;  // a splash lasts a sixth of a second

// The turn about the way up that faces −z toward `facing` (the game's: forward is (sin yaw, 0, −cos yaw)).
Quat facing_turn(math::Vec3 facing) {
    const double yaw = det::atan2(static_cast<double>(facing.x), static_cast<double>(-facing.z));
    return Quat::about({0, 1, 0}, static_cast<float>(-yaw));
}

// A warden's body at rest, feet at the origin facing −z: legs, a torso, a head, two arms; each part bent by its
// own joint.
geom::Mesh warden_body() {
    geom::Mesh body;
    const auto part = [&](geom::Mesh shape, const math::Mat4& place, Joint joint) {
        shape.joints.assign(shape.positions.size(), {joint, 0, 0, 0});
        shape.weights.assign(shape.positions.size(), {1, 0, 0, 0});
        (void)geom::append(body, shape, place);
    };
    for (const auto& [side, joint] : {std::pair{-0.17f, leg_left}, std::pair{0.17f, leg_right}}) part(geom::cylinder(0.11f, 0.85f, 16), math::translation({side, 0.43f, 0}), joint);
    part(geom::box({0.3f, 0.33f, 0.2f}), math::translation({0, 1.2f, 0}), spine);
    part(geom::box({0.17f, 0.14f, 0.18f}), math::translation({0, 1.68f, 0}), head);
    part(geom::box({0.07f, 0.3f, 0.07f}), math::translation({-0.4f, 1.18f, 0}), arm_left);
    part(geom::box({0.07f, 0.3f, 0.07f}), math::translation({0.4f, 1.18f, 0}), arm_right);
    // The barrel on the right arm's end.
    part(geom::box({0.04f, 0.04f, 0.16f}), math::translation({0.4f, 0.86f, -0.1f}), arm_right);
    return body;
}

// A shipping container's box lying along z (half 1.2 × 1.3 × 3), its pictures laid in metres across each face — so
// the corrugation's ridges are as far apart on a side as on an end, whatever the face's size.
constexpr math::Vec3 container_half{1.2f, 1.3f, 3};
geom::Mesh container() {
    geom::Mesh made = geom::box(container_half);
    for (std::size_t index = 0; index < made.positions.size(); ++index) {
        const math::Vec3 at = made.positions[index], normal = made.normals[index];
        const math::Vec3 right{made.tangents[index].x, made.tangents[index].y, made.tangents[index].z}, up = math::cross(normal, right);
        made.uvs[index] = {math::dot(at, right), -math::dot(at, up)};
    }
    return made;
}
// The corrugation as a normal picture, one ridge across it: flat crests and troughs, sloping flanks between
// (a trapezoid, as the steel is pressed), its red the slope across, blue out.
constexpr int ridge_texels = 64;
constexpr float ridge_period = 0.28f;  // m from a crest to the next
std::vector<std::uint8_t> ridges() {
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(ridge_texels * 4 * 4));
    for (int column = 0; column < ridge_texels; ++column) {
        const float phase = (static_cast<float>(column) + 0.5f) / ridge_texels;  // 0 … 1 across a ridge
        // Crest [0, 0.3), down [0.3, 0.5), trough [0.5, 0.8), up [0.8, 1): the slope of the height across.
        const float slope = phase < 0.3f ? 0.0f : phase < 0.5f ? -1.0f : phase < 0.8f ? 0.0f : 1.0f;
        const float across = -slope * 0.55f, length = std::sqrt(across * across + 1);
        for (int row = 0; row < 4; ++row) {
            const std::size_t at = static_cast<std::size_t>((row * ridge_texels + column) * 4);
            rgba[at] = static_cast<std::uint8_t>(std::lround((across / length * 0.5f + 0.5f) * 255));
            rgba[at + 1] = 128;
            rgba[at + 2] = static_cast<std::uint8_t>(std::lround((1 / length * 0.5f + 0.5f) * 255));
            rgba[at + 3] = 255;
        }
    }
    return rgba;
}

// The watchkeeper's rifle as held, its muzzle at the origin's −z end: a receiver, a barrel, a grip, a sight.
geom::Mesh rifle() {
    geom::Mesh gun;
    (void)geom::append(gun, geom::box({0.024f, 0.034f, 0.1f}), math::translation({0, 0, 0}));
    (void)geom::append(gun, geom::cylinder(0.009f, 0.24f, 12), math::Transform{{0, 0.012f, -0.21f}, Quat::about({1, 0, 0}, static_cast<float>(pi / 2)), {1, 1, 1}}.matrix());
    (void)geom::append(gun, geom::box({0.014f, 0.045f, 0.018f}), math::Transform{{0, -0.065f, 0.05f}, Quat::about({1, 0, 0}, -0.3f), {1, 1, 1}}.matrix());
    (void)geom::append(gun, geom::box({0.006f, 0.012f, 0.02f}), math::translation({0, 0.044f, -0.04f}));
    (void)geom::append(gun, geom::box({0.02f, 0.03f, 0.07f}), math::translation({0, -0.008f, 0.16f}));
    return gun;
}

}  // namespace

std::expected<Picture, std::string> Picture::make(const Level& level) {
    Picture made;
    // Meshes: a box of half 1, a ball of radius 1, a post (radius 1, height 2), the sea, then a body per warden.
    for (geom::Mesh shape : {geom::box({1, 1, 1}), geom::sphere(1, 16, 32), geom::cylinder(1, 2, 24), geom::sheet(600, 600, 4, 4), rifle(), container()}) {
        auto clustered = geom::clustered(shape);
        if (!clustered) return std::unexpected(std::string("a mesh of the picture"));
        made.made_.push_back(std::move(*clustered));
    }
    auto body = geom::clustered(warden_body());
    if (!body) return std::unexpected(std::string("the warden's body"));
    made.body_ = std::move(*body);
    for (std::size_t index = 0; index < level.wardens.size(); ++index) made.made_.push_back(made.body_);
    for (const geom::ClusteredMesh& one : made.made_) made.meshes_.push_back(&one), made.grown_.push_back(geom::bvh_of(one.mesh));
    for (std::size_t index = 0; index < made.grown_.size(); ++index) made.trees_.push_back(index == sea_mesh ? nullptr : &made.grown_[index]);

    // The skeleton: hips at 0.85 m, the spine above, the head, the legs at the hips' sides, the arms at the shoulders.
    auto bones = skeleton::Skeleton::make({{"hips", -1, {.translation = {0, 0.85f, 0}}},
                                           {"spine", hips, {.translation = {0, 0.15f, 0}}},
                                           {"head", spine, {.translation = {0, 0.55f, 0}}},
                                           {"leg-left", hips, {.translation = {-0.17f, 0, 0}}},
                                           {"leg-right", hips, {.translation = {0.17f, 0, 0}}},
                                           {"arm-left", spine, {.translation = {-0.4f, 0.45f, 0}}},
                                           {"arm-right", spine, {.translation = {0.4f, 0.45f, 0}}}});
    if (!bones) return std::unexpected(bones.error().text);
    made.skeleton_ = std::move(*bones);
    made.posed_.assign(made.skeleton_.rest().begin(), made.skeleton_.rest().end());
    made.model_.resize(made.skeleton_.size()), made.skin_.resize(made.skeleton_.size());

    // Materials: base, glow, roughness, metal.
    auto& materials = made.materials_;
    materials.resize(materials_count);
    materials[wet_quay] = {{0.05f, 0.055f, 0.065f}, {}, 0.28f, 0};
    materials[concrete] = {{0.16f, 0.16f, 0.17f}, {}, 0.9f, 0};
    materials[rust_red] = {{0.32f, 0.07f, 0.04f}, {}, 0.55f, 0};
    materials[steel_blue] = {{0.05f, 0.12f, 0.28f}, {}, 0.5f, 0};
    materials[sea_green] = {{0.05f, 0.18f, 0.1f}, {}, 0.55f, 0};
    materials[ochre] = {{0.38f, 0.24f, 0.05f}, {}, 0.6f, 0};
    materials[dull_grey] = {{0.2f, 0.2f, 0.22f}, {}, 0.5f, 0};
    materials[wood] = {{0.3f, 0.18f, 0.08f}, {}, 0.85f, 0};
    materials[iron] = {{0.25f, 0.25f, 0.27f}, {}, 0.45f, 1};
    materials[warden_rust] = {{0.3f, 0.15f, 0.08f}, {}, 0.65f, 0.6f};
    materials[warm_globe] = {{0.1f, 0.1f, 0.1f}, {9.0f, 5.0f, 1.6f}};
    materials[cold_globe] = {{0.1f, 0.1f, 0.1f}, {3.0f, 5.0f, 8.0f}};
    materials[eye_patrol] = {{0.05f, 0.05f, 0.05f}, {0.4f, 2.5f, 2.0f}};
    materials[eye_search] = {{0.05f, 0.05f, 0.05f}, {4.0f, 2.2f, 0.3f}};
    materials[eye_chase] = {{0.05f, 0.05f, 0.05f}, {7.0f, 0.4f, 0.2f}};
    materials[beacon_glass] = {{0.2f, 0.12f, 0.05f}, {0.3f, 0.15f, 0.03f}};
    materials[gun_metal] = {{0.05f, 0.05f, 0.06f}, {}, 0.4f, 1};
    materials[flash] = {{1, 1, 1}, {30.0f, 18.0f, 6.0f}};
    materials[stone] = {{0.12f, 0.12f, 0.13f}, {}, 0.95f, 0};
    materials[sea] = {{0.01f, 0.014f, 0.02f}, {}, 0.08f, 0};
    // The containers' paint over corrugated steel: a ridge every 0.28 m across each face.
    const std::vector<std::uint8_t> ridge_picture = ridges();
    auto ridged = mesh::Texture::made(ridge_picture, ridge_texels, 4, mesh::Coding::plain);
    if (!ridged) return std::unexpected(std::string("the corrugation's picture"));
    made.pictures_.push_back(std::move(*ridged));
    made.textures_ = {&made.pictures_.front()};
    for (const Material paint : paints) {
        materials[paint].normal = 0;
        materials[paint].placing.normal = mesh::Placing::made({0, 0}, 0, {1 / ridge_period, 1});
    }
    materials[scorch] = {{0.02f, 0.018f, 0.016f}, {}, 0.95f, 0};
    materials[hole] = {{0.003f, 0.003f, 0.003f}, {}, 1, 0};
    materials[searchlight] = {{0.1f, 0.1f, 0.1f}, {12.0f, 12.0f, 10.0f}};
    materials[searchlight_out] = {{0.04f, 0.04f, 0.045f}, {}, 0.4f, 1};
    materials[fuse_off] = {{0.05f, 0.02f, 0.02f}, {2.5f, 0.15f, 0.1f}};
    materials[fuse_on] = {{0.02f, 0.05f, 0.02f}, {0.2f, 3.0f, 0.6f}};

    // The fixed boxes: the quay's slab wet, the breakwater stone, low walls and the warehouse concrete, the
    // containers painted (by their place: the same each run); crates are the bodies' and placed each frame.
    auto& world = made.world_;
    const auto add = [&](scene::Id id, std::uint32_t which, std::uint32_t material, const math::Mat4& where, bool casts = true) {
        return world.add({.id = id, .mesh = which, .material = material, .world = where, .bounds = geom::bounds(made.made_[which].mesh), .casts = casts}).has_value();
    };
    bool fine = add(sea_id, sea_mesh, sea, math::translation({0, -1.2f, 0}), false);
    std::uint32_t box_number = 0, crate_number = 0;
    for (const Box& box : level.boxes) {
        if (box.crate) {
            made.crate_halves_.push_back(box.half);
            fine = fine && add(crate_ids + crate_number++, box_mesh, wood, placed(box.at, box.half));
            continue;
        }
        Material material = concrete;
        if (box_number == 0) material = wet_quay;
        else if (box_number == 1) material = stone;
        else if (box.half.y > 1.2f && box.half.y < 1.4f) material = paints[static_cast<std::size_t>(std::abs(static_cast<int>(box.at.x * 3 + box.at.z * 7 + box.at.y))) % paints.size()];
        if (std::ranges::contains(paints, material)) {
            // A container: the container's box, turned a quarter about the way up when it lies along x.
            const bool along_x = box.half.x > box.half.z;
            const math::Vec3 size = along_x ? math::Vec3{box.half.z / container_half.x, box.half.y / container_half.y, box.half.x / container_half.z}
                                            : math::Vec3{box.half.x / container_half.x, box.half.y / container_half.y, box.half.z / container_half.z};
            fine = fine && add(box_ids + box_number++, container_mesh, material, placed(box.at, size, along_x ? Quat::about({0, 1, 0}, static_cast<float>(pi / 2)) : Quat{}));
            continue;
        }
        fine = fine && add(box_ids + box_number++, box_mesh, material, placed(box.at, box.half));
    }
    // Lamps: an iron post, a globe that does not stand in its own light's way.
    made.lookouts_ = !level.lookouts.empty();
    for (std::size_t index = 0; index < lamps.size(); ++index) {
        if (made.lookouts_ && out_for_lookouts(index)) continue;
        const Lamp lamp = lamps[index];
        fine = fine && add(lamp_ids + index * 2, post_mesh, iron, placed({lamp.x, lamp_height / 2, lamp.z}, {0.09f, lamp_height / 2, 0.09f}));
        fine = fine && add(lamp_ids + index * 2 + 1, ball_mesh, lamp.warm ? warm_globe : cold_globe, placed({lamp.x, lamp_height, lamp.z}, {0.22f, 0.22f, 0.22f}), false);
        fine = fine && world.add(scene::Light{.id = 10 + index, .kind = scene::LightKind::point, .colour = lamp.warm ? math::Vec3{1, 0.62f, 0.25f} : math::Vec3{0.55f, 0.75f, 1},
                                              .intensity = 3.2f, .at = {lamp.x, lamp_height, lamp.z}, .range = 16})
                                 .has_value();
    }
    // The beacon: a post and its glass at the end of the breakwater.
    fine = fine && add(beacon_ids, post_mesh, iron, placed(level.beacon + math::Vec3{0, (beacon_height - 0.5f) / 2, 0}, {0.15f, (beacon_height - 0.5f) / 2, 0.15f}));
    fine = fine && add(beacon_ids + 1, ball_mesh, beacon_glass, placed(level.beacon + math::Vec3{0, beacon_height, 0}, {0.5f, 0.5f, 0.5f}), false);
    // The second night's searchlights (an iron mast, the lamp; its beam placed each frame) and fuse boxes (an iron
    // post, the panel red until it is on).
    for (std::size_t index = 0; index < level.lookouts.size(); ++index) {
        const math::Vec3 lamp = level.lookouts[index].at;
        fine = fine && add(lookout_ids + index * 2, post_mesh, iron, placed(lamp - math::Vec3{0, mast / 2, 0}, {0.07f, mast / 2, 0.07f}));
        fine = fine && add(lookout_ids + index * 2 + 1, box_mesh, searchlight, placed(lamp, {0.3f, 0.25f, 0.3f}), false);
    }
    for (std::size_t index = 0; index < level.fuses.size(); ++index) {
        const math::Vec3 box = level.fuses[index];
        fine = fine && add(fuse_ids + index * 2, post_mesh, iron, placed(box + math::Vec3{0, 0.55f, 0}, {0.06f, 0.55f, 0.06f}));
        fine = fine && add(fuse_ids + index * 2 + 1, box_mesh, fuse_off, placed(box + math::Vec3{0, 1.2f, 0}, {0.22f, 0.3f, 0.12f}), false);
    }
    // The floodlight on the warehouse, the moon.
    fine = fine && world.add(scene::Light{.id = 1, .kind = scene::LightKind::spot, .colour = {1, 0.97f, 0.9f}, .intensity = 1.0f, .at = {-31.5f, 12, 0},
                                          .toward = math::normalized(math::Vec3{1, -0.4f, 0}), .range = 50, .cone = 0.95f, .inner_cone = 0.1f})
                             .has_value();
    fine = fine && world.add(scene::Light{.id = 2, .kind = scene::LightKind::sun, .colour = {0.6f, 0.7f, 1}, .intensity = 0.05f, .toward = {0.3f, -1, 0.4f}}).has_value();
    // The wardens, their eyes; the gun and its flash (placed each frame).
    for (std::size_t index = 0; index < level.wardens.size(); ++index) {
        fine = fine && add(warden_ids + index + 1, first_body + static_cast<std::uint32_t>(index), warden_rust, math::translation(level.wardens[index].from));
        fine = fine && add(eye_ids + index + 1, ball_mesh, eye_patrol, placed(level.wardens[index].from, {0.05f, 0.05f, 0.05f}), false);
    }
    fine = fine && add(gun_id, gun_mesh, gun_metal, math::Mat4{}, false);
    fine = fine && add(flash_id, ball_mesh, flash, math::Mat4{}, false);
    // The marks of shots, each a scorch and its hole: there to be placed (hidden until a shot leaves one).
    for (std::size_t index = 0; index < kept_marks; ++index) {
        fine = fine && world.add({.id = mark_ids + index * 2, .mesh = post_mesh, .material = scorch, .bounds = geom::bounds(made.made_[post_mesh].mesh), .hidden = true, .casts = false}).has_value();
        fine = fine && world.add({.id = mark_ids + index * 2 + 1, .mesh = post_mesh, .material = hole, .bounds = geom::bounds(made.made_[post_mesh].mesh), .hidden = true, .casts = false}).has_value();
    }
    if (!fine) return std::unexpected(std::string("the scene refused an instance or a light"));

    // A drop's shape: a line down the middle of a square, soft at its sides and fading at its ends.
    constexpr int streak_size = 32;
    std::vector<std::uint8_t> streak(static_cast<std::size_t>(streak_size * streak_size * 4), 0);
    for (int row = 0; row < streak_size; ++row)
        for (int column = 0; column < streak_size; ++column) {
            const float across = std::abs(static_cast<float>(column) + 0.5f - streak_size / 2.0f), along = std::abs(static_cast<float>(row) + 0.5f - streak_size / 2.0f) / (streak_size / 2.0f);
            const float cover = std::clamp(1.8f - across, 0.0f, 1.0f) * std::clamp(1 - along * along, 0.0f, 1.0f);
            const std::size_t at = static_cast<std::size_t>((row * streak_size + column) * 4);
            streak[at] = streak[at + 1] = streak[at + 2] = 255, streak[at + 3] = static_cast<std::uint8_t>(std::lround(cover * 255));
        }
    auto shape = mesh::Texture::made(streak, streak_size, streak_size);
    if (!shape) return std::unexpected(std::string("the drop's shape"));
    made.streak_ = std::move(*shape);
    made.drops_.resize(drops), made.splashes_.resize(splashes);

    made.options_ = {.background = {0.004f, 0.005f, 0.01f}, .ambient = {0.006f, 0.007f, 0.012f}, .fog = {.colour = {0.02f, 0.026f, 0.04f}, .density = 0.03f, .base = 0, .falloff = 0.3f},
                     .environment = {.on = true, .above = {0.01f, 0.014f, 0.03f}, .level = {0.035f, 0.04f, 0.06f}, .below = {0.004f, 0.004f, 0.005f}}};
    return made;
}

mesh::Assets Picture::assets(bool shadows) const noexcept {
    return {meshes_, materials_, shadows ? std::span<const geom::Bvh* const>(trees_) : std::span<const geom::Bvh* const>(), textures_};
}

void keep(const State& state, Poses& into) {
    into.keeper = state.keeper.at, into.yaw = state.keeper.yaw, into.pitch = state.keeper.pitch;
    into.wardens.clear(), into.facing.clear();
    for (const Warden& warden : state.wardens) into.wardens.push_back(warden.at), into.facing.push_back(warden.facing);
}

Vec3 Picture::place_of(const State& state, std::size_t warden) const {
    const Vec3 now = state.wardens[warden].at;
    if (!between_.before || warden >= between_.before->wardens.size()) return now;
    const Vec3 before = between_.before->wardens[warden];
    return before + (now - before) * between_.alpha;
}
Vec3 Picture::facing_of(const State& state, std::size_t warden) const {
    const Vec3 now = state.wardens[warden].facing;
    if (!between_.before || warden >= between_.before->facing.size()) return now;
    const Vec3 before = between_.before->facing[warden];
    const Vec3 mixed = before + (now - before) * between_.alpha;
    const float length = math::length(mixed);
    return length > 1e-4f ? mixed * (1 / length) : now;
}
Vec3 Picture::eye_of(const State& state) const {
    const Vec3 now = quay::eye(state);
    if (!between_.before) return now;
    return between_.before->keeper + (state.keeper.at - between_.before->keeper) * between_.alpha + (now - state.keeper.at);
}
Vec3 Picture::looking_of(const State& state) const {
    if (!between_.before) return quay::looking(state);
    const auto yaw = static_cast<double>(between_.before->yaw + (state.keeper.yaw - between_.before->yaw) * between_.alpha);
    const auto pitch = static_cast<double>(between_.before->pitch + (state.keeper.pitch - between_.before->pitch) * between_.alpha);
    return {static_cast<float>(det::sin(yaw) * det::cos(pitch)), static_cast<float>(det::sin(pitch)), static_cast<float>(-det::cos(yaw) * det::cos(pitch))};
}
double Picture::time_of(const State& state) const {
    return static_cast<double>(state.frame) - (between_.before ? 1.0 - static_cast<double>(between_.alpha) : 0.0);
}

// The wardens bent by their skeletons: walking (legs and arms swinging, the hips bobbing), standing to look about,
// aiming (the gun arm raised), or lying where they fell.
void Picture::pose(const State& state) {
    for (std::size_t index = 0; index < state.wardens.size(); ++index) {
        const Warden& warden = state.wardens[index];
        std::ranges::copy(skeleton_.rest(), posed_.begin());
        const bool down = warden.health <= 0;
        const bool still = warden.mind == Mind::search && math::length(math::Vec3{warden.heading_for.x - warden.at.x, 0, warden.heading_for.z - warden.at.z}) < 1.5f;
        const double phase = time_of(state) * 2 * pi * 1.6 / steps_per_second + static_cast<double>(index) * 1.7;
        const float swing = down || still ? 0.0f : 0.5f, step = static_cast<float>(det::sin(phase));
        posed_[leg_left].rotation = Quat::about({1, 0, 0}, swing * step);
        posed_[leg_right].rotation = Quat::about({1, 0, 0}, -swing * step);
        posed_[arm_left].rotation = Quat::about({1, 0, 0}, -0.6f * swing * step);
        posed_[arm_right].rotation = warden.mind == Mind::chase ? Quat::about({1, 0, 0}, 1.45f) : Quat::about({1, 0, 0}, 0.6f * swing * step);
        posed_[hips].translation.y += 0.03f * swing * static_cast<float>(std::abs(det::cos(phase)));
        if (still) posed_[head].rotation = Quat::about({0, 1, 0}, static_cast<float>(det::sin(time_of(state) * 0.05)) * 0.6f);
        if (down) posed_[hips].translation.y = 0.2f, posed_[hips].rotation = Quat::about({1, 0, 0}, static_cast<float>(pi / 2));
        skeleton::model(skeleton_, posed_, model_);
        skeleton::skin(skeleton_, model_, skin_);
        geom::ClusteredMesh& bent = made_[first_body + index];
        mesh::bend(body_, skin_, bent, room_);
        const math::Mat4 where = placed(place_of(state, index), {1, 1, 1}, facing_turn(facing_of(state, index)));
        put(world_, {.id = warden_ids + index + 1, .mesh = first_body + static_cast<std::uint32_t>(index), .material = warden_rust, .world = where, .bounds = geom::bounds(bent.mesh)});
        // Its eye: on the head's front, the colour of its mind; gone when it is down.
        const math::Vec3 eye_at = math::point(where * model_[head], {0, 0.05f, -0.19f});
        const Material eye = warden.mind == Mind::chase ? eye_chase : warden.mind == Mind::search ? eye_search : eye_patrol;
        put(world_, {.id = eye_ids + index + 1, .mesh = ball_mesh, .material = eye, .world = placed(eye_at, {0.05f, 0.05f, 0.05f}), .bounds = geom::bounds(made_[ball_mesh].mesh),
                          .hidden = down, .casts = false});
    }
    for (std::size_t index = 0; index < state.crates.size() && index < crate_halves_.size(); ++index)
        if (const auto body = state.bodies->pose(state.crates[index]))
            put(world_, {.id = crate_ids + index, .mesh = box_mesh, .material = wood, .world = placed(body->at, crate_halves_[index], body->turn), .bounds = geom::bounds(made_[box_mesh].mesh)});
}

// The beacon's light as it is worked (and lit), the flashes of this step's shots.
void Picture::lights(const State& state) {
    const float worked = std::min(1.0f, static_cast<float>(state.keeper.lighting) / steps_per_second), lit = state.outcome == Outcome::won ? 1.0f : worked;
    materials_[beacon_glass].emissive = math::Vec3{0.3f, 0.15f, 0.03f} + math::Vec3{24, 12, 3} * lit;
    const math::Vec3 lamp = state.beacon + math::Vec3{0, beacon_height, 0};
    (void)world_.remove_light(3);
    (void)world_.add(scene::Light{.id = 3, .kind = scene::LightKind::point, .colour = {1, 0.55f, 0.2f}, .intensity = 0.6f + 5 * lit, .at = lamp, .range = 30});
    // The searchlights' beams, where each points now — out with its lamp; the fuse boxes' panels.
    for (std::size_t index = 0; index < state.lookouts.size(); ++index) {
        const Searchlight& light = state.lookouts[index];
        const scene::Id id = searchlight_light + index;
        (void)world_.remove_light(id);
        const bool out = light.health <= 0;
        const math::Vec3 lamp = light.post.at;
        put(world_, {.id = lookout_ids + index * 2 + 1, .mesh = box_mesh, .material = out ? searchlight_out : searchlight, .world = placed(lamp, {0.3f, 0.25f, 0.3f}),
                     .bounds = geom::bounds(made_[box_mesh].mesh), .casts = false});
        if (!out)
            (void)world_.add(scene::Light{.id = id, .kind = scene::LightKind::spot, .colour = {0.9f, 0.95f, 1}, .intensity = 9, .at = lamp,
                                          .toward = math::normalized(light.falls - lamp), .range = 45, .cone = 0.24f, .inner_cone = 0.12f});
    }
    for (std::size_t index = 0; index < state.fuses.size(); ++index)
        put(world_, {.id = fuse_ids + index * 2 + 1, .mesh = box_mesh, .material = state.fused[index] >= fuse_steps ? fuse_on : fuse_off,
                     .world = placed(state.fuses[index] + math::Vec3{0, 1.2f, 0}, {0.22f, 0.3f, 0.12f}), .bounds = geom::bounds(made_[box_mesh].mesh), .casts = false});
    for (const scene::Id id : flashes_) (void)world_.remove_light(id);
    flashes_.clear();
    // One flash a frame — the watchkeeper's shot first — so the lights are eight at most: what a device lights by.
    const auto keeper_shot = std::ranges::find_if(state.shots, [](const Shot& shot) { return shot.by == 0; });
    const Shot* const first = keeper_shot != state.shots.end() ? &*keeper_shot : state.shots.empty() ? nullptr : &state.shots.front();
    if (first) {
        const Shot& shot = *first;
        const scene::Id id = 20 + flashes_.size();
        const math::Vec3 at = shot.by == 0 ? shot.from + looking(state) * 0.6f + math::Vec3{0, -0.1f, 0} : shot.from;
        if (world_.add(scene::Light{.id = id, .kind = scene::LightKind::point, .colour = {1, 0.75f, 0.4f}, .intensity = 4, .at = at, .range = 9})) flashes_.push_back(id);
    }
}

// Each mark among the last shots' — a scorch on the surface, its hole in the middle — the rest hidden.
void Picture::marks(const State& state) {
    const auto& bounds = geom::bounds(made_[post_mesh].mesh);
    for (std::size_t index = 0; index < kept_marks; ++index) {
        const bool there = index < state.marks.size();
        const Mark mark = there ? state.marks[index] : Mark{};
        const Quat turn = up_to(mark.normal);
        const float size = 0.07f + 0.05f * unit(mark.frame, 7);
        put(world_, {.id = mark_ids + index * 2, .mesh = post_mesh, .material = scorch, .world = placed(mark.at + mark.normal * 0.004f, {size, 0.002f, size}, turn), .bounds = bounds,
                     .hidden = !there, .casts = false});
        put(world_, {.id = mark_ids + index * 2 + 1, .mesh = post_mesh, .material = hole, .world = placed(mark.at + mark.normal * 0.008f, {0.018f, 0.002f, 0.018f}, turn), .bounds = bounds,
                     .hidden = !there, .casts = false});
    }
}

// The rain about the eye: drops falling in the box that goes with it and splashes where drops meet the ground, each
// lit by the lamps (and the beacon) as far as it is from them — rain is seen where light falls through it.
void Picture::weather(const State& state) {
    const math::Vec3 eye = eye_of(state);
    const float seconds = static_cast<float>(time_of(state)) / steps_per_second;
    const float worked = std::min(1.0f, static_cast<float>(state.keeper.lighting) / steps_per_second), lit = state.outcome == Outcome::won ? 1.0f : worked;
    const math::Vec3 beacon = state.beacon + math::Vec3{0, beacon_height, 0};
    const auto light_at = [&](math::Vec3 at) {
        math::Vec3 sum{0.012f, 0.014f, 0.02f};  // the light from everywhere
        for (std::size_t index = 0; index < lamps.size(); ++index) {
            if (lookouts_ && out_for_lookouts(index)) continue;
            const Lamp lamp = lamps[index];
            const math::Vec3 way = at - math::Vec3{lamp.x, lamp_height, lamp.z};
            const float near = 1 / (1 + math::dot(way, way) * 0.12f);
            sum = sum + (lamp.warm ? math::Vec3{1, 0.62f, 0.25f} : math::Vec3{0.55f, 0.75f, 1}) * (0.5f * near);
        }
        const math::Vec3 way = at - beacon;
        sum = sum + math::Vec3{1, 0.55f, 0.2f} * ((0.05f + 0.6f * lit) / (1 + math::dot(way, way) * 0.05f));
        return sum;
    };
    const float half = rain_across / 2, height = rain_top - rain_bottom;
    for (std::uint32_t number = 0; number < drops; ++number) {
        const float x = wrapped(unit(number, 1) * rain_across, eye.x - half, rain_across), z = wrapped(unit(number, 2) * rain_across, eye.z - half, rain_across);
        const float y = rain_top - std::fmod(unit(number, 3) * height + seconds * fall, height);
        const math::Vec3 at{x, y, z};
        const math::Vec3 light = light_at(at);
        drops_[number] = {.at = at, .size = drop_size, .colour = {light.x, light.y, light.z, 1}, .turn = slant, .id = number};
    }
    // Splashes: each lasts `splash_steps` and then is somewhere else, where the ground under it is.
    for (std::uint32_t number = 0; number < splashes; ++number) {
        const std::uint64_t offset = static_cast<std::uint64_t>(unit(number, 4) * splash_steps), cycle = (state.frame + offset) / splash_steps;
        const float age = static_cast<float>((state.frame + offset) % splash_steps) / splash_steps;
        const std::uint64_t key = cycle * 1000003ull + number;
        const float x = eye.x + (unit(key, 5) - 0.5f) * 24, z = eye.z + (unit(key, 6) - 0.5f) * 24;
        const auto ground = state.bodies ? state.bodies->ray({x, 6, z}, {x, -0.5f, z}) : std::nullopt;
        if (!ground || ground->normal.y < 0.7f) {
            splashes_[number] = {.at = {x, -100, z}, .size = 0, .colour = {0, 0, 0, 0}, .id = number};
            continue;
        }
        const math::Vec3 at = ground->point + math::Vec3{0, 0.03f, 0};
        const math::Vec3 light = light_at(at) * ((1 - age) * 1.4f);
        splashes_[number] = {.at = at, .size = 0.04f + 0.12f * age, .colour = {light.x, light.y, light.z, 1}, .id = number};
    }
    batches_ = {mrender::particle::Batch{.particles = drops_, .blend = mrender::particle::Blend::add, .soft = 0.2f, .sprite = &streak_, .id = rain_id},
                mrender::particle::Batch{.particles = splashes_, .blend = mrender::particle::Blend::add, .soft = 0.02f, .id = splash_id}};
}

void Picture::prepare(const State& state, Between between) {
    between_ = between;
    world_.settle();  // the last frame's changes: this frame's are kept for whichever pass draws it
    pose(state);
    lights(state);
    marks(state);
    weather(state);
    // The view from the watchkeeper's eye, 100° across.
    const math::Vec3 eye = eye_of(state), look = looking_of(state);
    const double half_across = static_cast<double>(view_half_angle) * pi / 180;
    const auto vertical = static_cast<float>(2 * det::atan(det::sin(half_across) / det::cos(half_across) / static_cast<double>(view_aspect)));
    view_ = {.view = math::look_at(eye, eye + look, {0, 1, 0}), .projection = math::perspective(vertical, view_aspect, 0.05f, 160.0f)};
    // The gun, held low and right in the view; its flash at the muzzle on a shot of the watchkeeper's.
    const auto from_eye = math::inverse(view_.view).value_or(math::Mat4{});
    put(world_, {.id = gun_id, .mesh = gun_mesh, .material = gun_metal, .world = from_eye * placed({0.075f, -0.07f, -0.2f}, {0.5f, 0.5f, 0.5f}, Quat::about({0, 1, 0}, 0.05f)), .bounds = geom::bounds(made_[gun_mesh].mesh), .casts = false});
    const bool fired = std::ranges::any_of(state.shots, [](const Shot& shot) { return shot.by == 0; });
    put(world_, {.id = flash_id, .mesh = ball_mesh, .material = flash, .world = from_eye * placed({0.075f, -0.064f, -0.4f}, {0.025f, 0.025f, 0.035f}), .bounds = geom::bounds(made_[ball_mesh].mesh),
                      .hidden = !fired, .casts = false});

    scene::extract(world_, view_, seen_);  // its lists emptied and filled again: no allocation on a steady frame
}

const mesh::Targets& Picture::draw(const State& state, const Frame& frame, Between between) {
    // docs: draw
    prepare(state, between);
    // The reference's shadows are traced through each mesh's tree: the bent bodies' made again (a device's maps need none).
    if (frame.shadows)
        for (std::size_t warden = 0; warden < bodies(); ++warden) grown_[body_mesh(warden)] = geom::bvh_of(made_[body_mesh(warden)].mesh);
    targets_.resize(frame.width, frame.height);
    mesh::Options options = options_;
    options.shadows = frame.shadows;
    pass_.draw(world_, seen_, view_, assets(frame.shadows), targets_, options);
    rained_ = mrender::particle::draw(batches_, view_, targets_);
    shown_ = targets_.colour;
    bright_ = frame.glow ? glow_.show(targets_.light, frame.width, frame.height, {.bloom = bloom(frame.width)}, shown_).bright : 0;
    return targets_;
    // docs: end
}

scene::Id Picture::instance_at(std::size_t pixel) const noexcept {
    if (pixel >= targets_.ids.size()) return 0;
    const mesh::Pixel who = targets_.ids[pixel];
    return who.draw == mesh::none || who.draw >= targets_.draws.size() ? 0 : targets_.draws[who.draw].id;
}
std::uint32_t Picture::warden_at(std::size_t pixel) const noexcept {
    const scene::Id id = instance_at(pixel);
    return id > warden_ids && id <= warden_ids + 64 ? static_cast<std::uint32_t>(id - warden_ids) : 0;
}

}  // namespace quay::picture
