// mlibs.math's rotations and placements that need trigonometry: slerp, squad, log and exp, decomposition. In
// double precision with det::'s functions and the five correctly rounded operations: the same bits everywhere.
module mlibs.math.api;

import std;

namespace mlibs::math {

namespace {

struct Quad {
    double x = 0, y = 0, z = 0, w = 1;
};

Quad wide(const Quat& rotation) noexcept {
    return {rotation.x, rotation.y, rotation.z, rotation.w};
}

Quat narrow(const Quad& rotation) noexcept {
    const double size = std::sqrt(rotation.x * rotation.x + rotation.y * rotation.y + rotation.z * rotation.z +
                                  rotation.w * rotation.w);
    if (!(size > 0)) return {};
    return {static_cast<float>(rotation.x / size), static_cast<float>(rotation.y / size),
            static_cast<float>(rotation.z / size), static_cast<float>(rotation.w / size)};
}

// The angle between two quaternions as vectors of four (half the rotation between them), by Kahan's
// 2·atan2(‖a − b‖, ‖a + b‖): exact to rounding at every angle, unlike acos of the dot product near 0.
double arc(const Quad& one, const Quad& other) noexcept {
    const double apart = (one.x - other.x) * (one.x - other.x) + (one.y - other.y) * (one.y - other.y) +
                         (one.z - other.z) * (one.z - other.z) + (one.w - other.w) * (one.w - other.w);
    const double along = (one.x + other.x) * (one.x + other.x) + (one.y + other.y) * (one.y + other.y) +
                         (one.z + other.z) * (one.z + other.z) + (one.w + other.w) * (one.w + other.w);
    return 2.0 * det::atan2(std::sqrt(apart), std::sqrt(along));
}

// The great circle from `from` to `to` as written (no side chosen).
Quat spherical(const Quat& from, const Quat& to, float share) noexcept {
    if (share == 0.0f) return from;
    if (share == 1.0f) return to;
    const Quad start = wide(from), end = wide(to);
    const double angle = arc(start, end), part = share;
    const double sine = det::sin(angle);
    double first = 1.0 - part, second = part;
    if (sine != 0.0) first = det::sin((1.0 - part) * angle) / sine, second = det::sin(part * angle) / sine;
    return narrow({start.x * first + end.x * second, start.y * first + end.y * second,
                   start.z * first + end.z * second, start.w * first + end.w * second});
}

}  // namespace

Quat slerp(const Quat& from, const Quat& to, float share) noexcept {
    return spherical(from, aligned(to, from), share);
}

float angle_between(const Quat& from, const Quat& to) noexcept {
    return static_cast<float>(2.0 * arc(wide(from), wide(aligned(to, from))));
}

Quat between(Vec3 from, Vec3 to) noexcept {
    const double x = from.x, y = from.y, z = from.z, u = to.x, v = to.y, w = to.z;
    const double first = std::sqrt(x * x + y * y + z * z), second = std::sqrt(u * u + v * v + w * w);
    if (!(first > 0) || !(second > 0)) return {};
    // From `from` to the direction halfway: half of the turn is the quaternion's own angle.
    const double a = x / first, b = y / first, c = z / first;
    const double i = a + u / second, j = b + v / second, k = c + w / second;
    if (i * i + j * j + k * k > 1e-24) return narrow({b * k - c * j, c * i - a * k, a * j - b * i, a * i + b * j + c * k});
    // Opposite: any axis square to it, from the coordinate it has least of.
    if (std::abs(a) <= std::abs(b) && std::abs(a) <= std::abs(c)) return narrow({0, c, -b, 0});
    if (std::abs(b) <= std::abs(c)) return narrow({-c, 0, a, 0});
    return narrow({b, -a, 0, 0});
}

Vec3 log(const Quat& rotation) noexcept {
    const double x = rotation.x, y = rotation.y, z = rotation.z;
    const double sine = std::sqrt(x * x + y * y + z * z);
    if (!(sine > 0)) return {};
    const double scale = det::atan2(sine, static_cast<double>(rotation.w)) / sine;
    return {static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(z * scale)};
}

Quat exp(Vec3 half_turn) noexcept {
    const double x = half_turn.x, y = half_turn.y, z = half_turn.z;
    const double angle = std::sqrt(x * x + y * y + z * z);
    if (!(angle > 0)) return {};
    const double scale = det::sin(angle) / angle;
    return narrow({x * scale, y * scale, z * scale, det::cos(angle)});
}

namespace {
struct Wide3 {
    double x = 0, y = 0, z = 0;
};
Wide3 cross_of(const Wide3& one, const Wide3& other) noexcept {
    return {one.y * other.z - one.z * other.y, one.z * other.x - one.x * other.z, one.x * other.y - one.y * other.x};
}
// v × w and v × (v × w) weighed: w + first·(v × w) + second·(v × (v × w)).
Vec3 weighed(Vec3 rotation_vector, Vec3 along, double first, double second) noexcept {
    const Wide3 axis{rotation_vector.x, rotation_vector.y, rotation_vector.z}, vector{along.x, along.y, along.z};
    const Wide3 once = cross_of(axis, vector), twice = cross_of(axis, once);
    return {static_cast<float>(vector.x + first * once.x + second * twice.x),
            static_cast<float>(vector.y + first * once.y + second * twice.y),
            static_cast<float>(vector.z + first * once.z + second * twice.z)};
}
double square_angle(Vec3 rotation_vector) noexcept {
    const double x = rotation_vector.x, y = rotation_vector.y, z = rotation_vector.z;
    return x * x + y * y + z * z;
}
}  // namespace

// J_r(v) = I − (1 − cos θ)/θ² [v]× + (θ − sin θ)/θ³ [v]×²; below θ = 1e-3 by the series' first two terms.
Vec3 turn_of_change(Vec3 rotation_vector, Vec3 change) noexcept {
    const double square = square_angle(rotation_vector);
    double first = 0, second = 0;
    if (square < 1e-6) {
        first = -(0.5 - square / 24.0), second = 1.0 / 6.0 - square / 120.0;
    } else {
        const double angle = std::sqrt(square);
        first = -(1.0 - det::cos(angle)) / square, second = (angle - det::sin(angle)) / (square * angle);
    }
    return weighed(rotation_vector, change, first, second);
}

// J_r(v)⁻¹ = I + ½[v]× + (1/θ² − (1 + cos θ)/(2θ sin θ)) [v]×²; below θ = 1e-3 by the series.
Vec3 change_of_turn(Vec3 rotation_vector, Vec3 turn) noexcept {
    const double square = square_angle(rotation_vector);
    double second = 0;
    if (square < 1e-6) {
        second = 1.0 / 12.0 + square / 720.0;
    } else {
        const double angle = std::sqrt(square);
        second = 1.0 / square - (1.0 + det::cos(angle)) / (2.0 * angle * det::sin(angle));
    }
    return weighed(rotation_vector, turn, 0.5, second);
}

Quat squad_control(const Quat& before, const Quat& here, const Quat& after) noexcept {
    const Quat back = conjugate(here);
    const Vec3 ahead = log(back * aligned(after, here)), behind = log(back * aligned(before, here));
    return here * exp((ahead + behind) * -0.25f);
}

Quat squad(const Quat& from, const Quat& from_control, const Quat& to_control, const Quat& to, float share) noexcept {
    if (share == 0.0f) return from;
    const bool flip = dot(from, to) < 0;
    const Quat end = flip ? Quat{-to.x, -to.y, -to.z, -to.w} : to;
    if (share == 1.0f) return end;
    const Quat end_control = flip ? Quat{-to_control.x, -to_control.y, -to_control.z, -to_control.w} : to_control;
    const Quat outer = spherical(from, end, share);
    const Quat inner = spherical(aligned(from_control, from), aligned(end_control, end), share);
    return spherical(outer, aligned(inner, outer), 2.0f * share * (1.0f - share));
}

std::optional<Transform> decompose(const Mat4& matrix) noexcept {
    for (const float value : matrix.values)
        if (!std::isfinite(value)) return std::nullopt;
    if (matrix.at(0, 3) != 0 || matrix.at(1, 3) != 0 || matrix.at(2, 3) != 0 || matrix.at(3, 3) != 1)
        return std::nullopt;
    std::array<std::array<double, 3>, 3> axes{};
    std::array<double, 3> sizes{};
    for (std::size_t column = 0; column < 3; ++column) {
        for (std::size_t row = 0; row < 3; ++row) axes[column][row] = matrix.at(column, row);
        const auto& axis = axes[column];
        sizes[column] = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
        if (!(sizes[column] > 0)) return std::nullopt;
    }
    const auto& [first, second, third] = axes;
    const double volume = first[0] * (second[1] * third[2] - second[2] * third[1]) -
                          second[0] * (first[1] * third[2] - first[2] * third[1]) +
                          third[0] * (first[1] * second[2] - first[2] * second[1]);
    if (volume < 0) sizes[0] = -sizes[0];
    const auto at = [&](std::size_t column, std::size_t row) { return axes[column][row] / sizes[column]; };
    // Shepperd's method: the largest of the four first.
    const double trace = at(0, 0) + at(1, 1) + at(2, 2);
    Quad turn;
    if (trace > 0) {
        const double root = std::sqrt(trace + 1.0) * 2;
        turn = {(at(1, 2) - at(2, 1)) / root, (at(2, 0) - at(0, 2)) / root, (at(0, 1) - at(1, 0)) / root, 0.25 * root};
    } else if (at(0, 0) > at(1, 1) && at(0, 0) > at(2, 2)) {
        const double root = std::sqrt(1.0 + at(0, 0) - at(1, 1) - at(2, 2)) * 2;
        turn = {0.25 * root, (at(1, 0) + at(0, 1)) / root, (at(2, 0) + at(0, 2)) / root, (at(1, 2) - at(2, 1)) / root};
    } else if (at(1, 1) > at(2, 2)) {
        const double root = std::sqrt(1.0 + at(1, 1) - at(0, 0) - at(2, 2)) * 2;
        turn = {(at(1, 0) + at(0, 1)) / root, 0.25 * root, (at(2, 1) + at(1, 2)) / root, (at(2, 0) - at(0, 2)) / root};
    } else {
        const double root = std::sqrt(1.0 + at(2, 2) - at(0, 0) - at(1, 1)) * 2;
        turn = {(at(2, 0) + at(0, 2)) / root, (at(2, 1) + at(1, 2)) / root, 0.25 * root, (at(0, 1) - at(1, 0)) / root};
    }
    if (turn.w < 0) turn = {-turn.x, -turn.y, -turn.z, -turn.w};
    return Transform{.translation = {matrix.at(3, 0), matrix.at(3, 1), matrix.at(3, 2)},
                     .rotation = narrow(turn),
                     .scale = {static_cast<float>(sizes[0]), static_cast<float>(sizes[1]), static_cast<float>(sizes[2])}};
}

Transform mix(const Transform& from, const Transform& to, float share) noexcept {
    if (share == 0.0f) return from;
    if (share == 1.0f) return {to.translation, aligned(to.rotation, from.rotation), to.scale};
    return {mix(from.translation, to.translation, share), slerp(from.rotation, to.rotation, share),
            mix(from.scale, to.scale, share)};
}

}  // namespace mlibs::math
