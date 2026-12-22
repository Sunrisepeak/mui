// omui.ui.viewport:model — a 3D scene as data: objects with a place, a turn and a size, and the lights over them. No
// picture and no input: what the viewport edits, what an editor (a scene document, a glTF's nodes) reads and writes,
// and what a test checks.
//
// An object is its id (a word without `.` or `/`), a mesh (`box`, `sphere`, `cylinder`, `plane`: unit-sized; or a
// number: the owner's own, `Viewport::use`), a colour or the owner's material number, and its place `position`, its
// turn `rotation` (a quaternion x, y, z, w) and its size `scale`. A turn is a quaternion so that a turn made and taken
// back is the very bits it was.
export module omui.ui.viewport:model;

import std;
import omui.core;
import mlibs.math;

export namespace omui::viewport {

using mlibs::math::Mat4;
using mlibs::math::Quat;
using mlibs::math::Vec3;
using mlibs::math::Vec3d;

enum class Builtin : std::uint8_t { box, sphere, cylinder, plane };
inline constexpr std::size_t builtin_meshes = 4;

struct Object {
    std::string  id, name;
    // One of the four unit meshes (`builtin`), or the owner's mesh number (`mesh` when `builtin` is not set).
    std::optional<Builtin>       builtin = Builtin::box;
    std::uint32_t                mesh = 0;
    std::optional<std::uint32_t> material;          // the owner's; none: `colour`
    Vec3         colour{0.72f, 0.72f, 0.74f};
    Vec3d        position;                          // in doubles: a drawing kilometres across has its tenth of a millimetre
    Quat         rotation;
    Vec3         scale{1, 1, 1};
    bool         locked = false, hidden = false;
};

struct Light {
    std::string kind = "sun";                       // `sun` or `point`
    Vec3         toward{-0.4f, -1, -0.5f}, colour{1, 0.97f, 0.92f};
    Vec3d        at;
    float        intensity = 0.9f, range = 20;
};

struct Scene {
    std::vector<Object> objects;
    std::vector<Light>  lights;
    [[nodiscard]] const Object* find(std::string_view id) const noexcept;
    [[nodiscard]] Object*       find(std::string_view id) noexcept;
    [[nodiscard]] std::string   free_id(std::string_view base) const;
};

// A scene from a value, a problem coming with its place (`objects[2].position: three numbers`); an empty or null value
// is no objects. And the value of a scene (read, written, read: the same).
[[nodiscard]] std::expected<Scene, std::string> read(const Value& value);
[[nodiscard]] Value                             write(const Scene& scene);

// Where an object is, seen from `from`: its place less that, its turn, its size, as one matrix.
[[nodiscard]] Mat4 matrix_of(const Object& object, Vec3d from = {}) noexcept;
// The number its instance has in mrender's scene: of the id, the same in every run.
[[nodiscard]] std::uint64_t instance_number(std::string_view id) noexcept;

[[nodiscard]] std::optional<std::string> parse_address(std::string_view text);  // `object.<id>`: its id
[[nodiscard]] std::string                address_of(std::string_view id);

// Three numbers (x, y, z) and four (x, y, z, w, a quaternion of length 1) as values, and back: none where the value is
// not a list of that many finite numbers.
[[nodiscard]] Value vec_value(Vec3 vector);
[[nodiscard]] Value vec_value(Vec3d vector);
[[nodiscard]] Value quat_value(Quat turn);
[[nodiscard]] std::optional<Vec3>  vec_of(const Value& value) noexcept;
[[nodiscard]] std::optional<Vec3d> place_of(const Value& value) noexcept;
[[nodiscard]] std::optional<Quat> quat_of(const Value& value) noexcept;

// A value to the nearest multiple of `step` (0, or less: as it is).
[[nodiscard]] double snapped(double value, double step) noexcept;

}  // namespace omui::viewport
