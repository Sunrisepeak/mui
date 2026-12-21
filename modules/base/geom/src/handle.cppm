// mlibs.geom.api:handle — a pointer's ray put on a handle's axis or plane (the foundation plan's ML17: what an
// editor's manipulator asks of the geometry; omui.ui.viewport drags with it).
//
//     const auto drag = geom::on_axis(pointer_ray, handle_origin, {1, 0, 0});     // along X
//     if (drag) move_by(drag->along - at_start);                                  // how far along the axis
//     const auto slide = geom::on_plane(pointer_ray, origin, {1, 0, 0}, {0, 1, 0}); // in the XY plane
//     if (slide) move_to(slide->first, slide->second);                              // coordinates along the two
//
// `on_axis` is the point of the axis nearest the ray (the pointer sees the axis where it is closest to it); `on_plane`
// is where the ray crosses the plane. Both work in double and give a number or a refusal, never a NaN:
//
//   - The view almost along the axis (the ray's sine to it below `least_sine`) or lying almost in the plane: the point
//     moves arbitrarily far for a small move of the pointer, and the caller is told `parallel`: it holds the handle
//     where it was (no other plane would be better: the ray's sine to every plane that holds the axis is the same).
//   - The crossing or the nearest point behind where the ray begins: `behind`.
//   - A ray or an axis of no length, or any number that is not finite: `degenerate`.
//
// A sine above the limit is exact to a few ulps in double, so a caller may hold a result to the digit: the same on
// every machine (only +, −, ×, ÷ and a square root, in a fixed order).
export module mlibs.geom.api:handle;

import std;
import mlibs.math;
import :solid;

export namespace mlibs::geom {

enum class DragRefusal : std::uint8_t { parallel, behind, degenerate };
[[nodiscard]] constexpr std::string_view text(DragRefusal why) noexcept {
    switch (why) {
        case DragRefusal::parallel: return "the view is almost along the handle's axis, or almost in its plane";
        case DragRefusal::behind: return "the nearest point lies behind where the ray begins";
        case DragRefusal::degenerate: return "a ray or an axis of no length, or a number that is not finite";
    }
    return "";
}

// The ray's sine to a line of direction `axis` must be at least this for a drag to be answered: about 0.057°.
inline constexpr double least_sine = 1e-3;

struct AxisDrag {
    double       along = 0;    // the nearest point's place on the axis: origin + along × the axis (a unit direction)
    mlibs::math::Vec3 point;   // that point
    double       gap = 0;      // how far the ray passes from it
    double       ray = 0;      // how far along the ray (a unit direction: a length) the two are nearest
    double       sine = 0;     // of the angle between the ray and the axis: how well the pointer sees the axis
};
struct PlaneDrag {
    double       first = 0, second = 0;  // the crossing's coordinates along the plane's two directions (unit)
    mlibs::math::Vec3 point;
    double       ray = 0;
    double       sine = 0;                // of the angle between the ray and the plane
};

[[nodiscard]] inline std::expected<AxisDrag, DragRefusal> on_axis(const Ray& pointer, mlibs::math::Vec3 origin, mlibs::math::Vec3 axis,
                                                                 double least = least_sine) noexcept {
    const auto finite = [](mlibs::math::Vec3 value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z); };
    if (!finite(pointer.from) || !finite(pointer.along) || !finite(origin) || !finite(axis)) return std::unexpected(DragRefusal::degenerate);
    const auto wide = [](mlibs::math::Vec3 value) { return std::array<double, 3>{value.x, value.y, value.z}; };
    const auto dot = [](const std::array<double, 3>& a, const std::array<double, 3>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    auto direction = wide(pointer.along);
    auto line = wide(axis);
    const double ray_size = std::sqrt(dot(direction, direction)), axis_size = std::sqrt(dot(line, line));
    if (!(ray_size > 0) || !(axis_size > 0)) return std::unexpected(DragRefusal::degenerate);
    for (std::size_t index = 0; index < 3; ++index) direction[index] /= ray_size, line[index] /= axis_size;
    const auto start = wide(pointer.from), base = wide(origin);
    const std::array<double, 3> apart{start[0] - base[0], start[1] - base[1], start[2] - base[2]};
    const double b = dot(direction, line), d = dot(direction, apart), e = dot(line, apart);
    const double denominator = 1.0 - b * b;  // the sine squared
    if (!(denominator > least * least)) return std::unexpected(DragRefusal::parallel);
    const double ray = (b * e - d) / denominator;
    const double along = (e - b * d) / denominator;
    if (!(ray >= 0)) return std::unexpected(DragRefusal::behind);
    if (!std::isfinite(along) || !std::isfinite(ray)) return std::unexpected(DragRefusal::degenerate);
    AxisDrag out;
    out.along = along;
    out.ray = ray;
    out.sine = std::sqrt(denominator);
    const std::array<double, 3> on_line{base[0] + line[0] * along, base[1] + line[1] * along, base[2] + line[2] * along};
    const std::array<double, 3> on_ray{start[0] + direction[0] * ray, start[1] + direction[1] * ray, start[2] + direction[2] * ray};
    out.point = {static_cast<float>(on_line[0]), static_cast<float>(on_line[1]), static_cast<float>(on_line[2])};
    const std::array<double, 3> between{on_ray[0] - on_line[0], on_ray[1] - on_line[1], on_ray[2] - on_line[2]};
    out.gap = std::sqrt(dot(between, between));
    return out;
}

// Where the ray crosses the plane through `origin` spanned by `first` and `second` (not parallel to each other), as
// coordinates along the two (their lengths are the units: unit directions give lengths).
[[nodiscard]] inline std::expected<PlaneDrag, DragRefusal> on_plane(const Ray& pointer, mlibs::math::Vec3 origin, mlibs::math::Vec3 first,
                                                                   mlibs::math::Vec3 second, double least = least_sine) noexcept {
    const auto finite = [](mlibs::math::Vec3 value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z); };
    if (!finite(pointer.from) || !finite(pointer.along) || !finite(origin) || !finite(first) || !finite(second)) return std::unexpected(DragRefusal::degenerate);
    const auto wide = [](mlibs::math::Vec3 value) { return std::array<double, 3>{value.x, value.y, value.z}; };
    const auto dot = [](const std::array<double, 3>& a, const std::array<double, 3>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto cross = [](const std::array<double, 3>& a, const std::array<double, 3>& b) {
        return std::array<double, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    };
    auto direction = wide(pointer.along);
    const auto u = wide(first), v = wide(second);
    auto normal = cross(u, v);
    const double ray_size = std::sqrt(dot(direction, direction)), normal_size = std::sqrt(dot(normal, normal));
    if (!(ray_size > 0) || !(normal_size > 0)) return std::unexpected(DragRefusal::degenerate);
    for (std::size_t index = 0; index < 3; ++index) direction[index] /= ray_size, normal[index] /= normal_size;
    const double facing = dot(direction, normal);
    if (!(std::abs(facing) > least)) return std::unexpected(DragRefusal::parallel);
    const auto start = wide(pointer.from), base = wide(origin);
    const std::array<double, 3> to_plane{base[0] - start[0], base[1] - start[1], base[2] - start[2]};
    const double ray = dot(to_plane, normal) / facing;
    if (!(ray >= 0)) return std::unexpected(DragRefusal::behind);
    const std::array<double, 3> at{start[0] + direction[0] * ray - base[0], start[1] + direction[1] * ray - base[1], start[2] + direction[2] * ray - base[2]};
    // at = first_coordinate × u + second_coordinate × v: the 2 × 2 of the Gram matrix.
    const double uu = dot(u, u), uv = dot(u, v), vv = dot(v, v), au = dot(at, u), av = dot(at, v);
    const double gram = uu * vv - uv * uv;
    if (!(gram > 0)) return std::unexpected(DragRefusal::degenerate);
    PlaneDrag out;
    out.first = (au * vv - av * uv) / gram;
    out.second = (av * uu - au * uv) / gram;
    out.ray = ray;
    out.sine = std::abs(facing);
    out.point = {static_cast<float>(base[0] + at[0]), static_cast<float>(base[1] + at[1]), static_cast<float>(base[2] + at[2])};
    if (!std::isfinite(out.first) || !std::isfinite(out.second)) return std::unexpected(DragRefusal::degenerate);
    return out;
}

}  // namespace mlibs::geom
