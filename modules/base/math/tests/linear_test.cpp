// mlibs.math's linear algebra (the foundation plan's M6.3): the conventions it states held by cases — right-handed,
// a column vector on the right, depth 0 … 1, a camera along −Z — the algebra's identities, and the bits of what
// is built from an angle pinned (the same on every platform).
import std;
import mlibs.math;
import mlibs.hash;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace mlibs::math;

namespace {
constexpr float quarter = 1.57079632679489661923f;
bool near_to(float one, float other, float within = 1e-5f) { return std::abs(one - other) <= within; }
bool near_to(Vec3 one, Vec3 other, float within = 1e-5f) { return near_to(one.x, other.x, within) && near_to(one.y, other.y, within) && near_to(one.z, other.z, within); }
bool near_to(const Mat4& one, const Mat4& other, float within = 1e-5f) {
    for (std::size_t index = 0; index < 16; ++index)
        if (!near_to(one.values[index], other.values[index], within)) return false;
    return true;
}
std::uint64_t bits(const Mat4& matrix) {
    mlibs::hash::Fnv1a hash;
    for (const float value : matrix.values) hash.f32(value);
    return hash.value();
}
}  // namespace

UTest cases{"math.linear", [] {
    "vectors: right-handed — x cross y is z; a length, a direction of length 1, and no direction invented for zero"_test = [] {
        constexpr Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
        static_assert(cross(x, y) == z && cross(y, z) == x && cross(z, x) == y);
        static_assert(dot(Vec3{1, 2, 3}, Vec3{4, -5, 6}) == 12.0f);
        static_assert(Vec3{1, 2, 3} + Vec3{1, 1, 1} * 2.0f - Vec3{0, 0, 1} == Vec3{3, 4, 4});
        static_assert(scaled({1, 2, 3}, {2, 3, 4}) == Vec3{2, 6, 12} && mix(Vec3{0, 0, 0}, Vec3{2, 4, 8}, 0.25f) == Vec3{0.5f, 1, 2});
        expect(eq(length(Vec3{3, 4, 12}), 13.0f));
        expect(near_to(length(normalized(Vec3{3, -4, 12})), 1.0f) && normalized(Vec3{}) == Vec3{});
        // In the plane, the same: 3-4-5, a direction of length 1, none invented for zero.
        using mlibs::math::Vec2;
        expect(length(Vec2{3, -4}) == 5.0f && normalized(Vec2{0, -2}) == Vec2{0, -1} && normalized(Vec2{}) == Vec2{});
        static_assert(Vec2::no_padding && sizeof(Vec2) == 2 * sizeof(float));
        static_assert(Vec4{Vec3{1, 2, 3}, 1}.xyz() == Vec3{1, 2, 3});
    };

    "a rotation: a quarter turn about z takes x to y; a product is the second, then the first; its conjugate undoes it"_test = [] {
        const Quat about_z = Quat::about({0, 0, 2}, quarter), about_x = Quat::about({1, 0, 0}, quarter);
        expect(near_to(rotate(about_z, {1, 0, 0}), {0, 1, 0}));
        expect(near_to(rotate(about_x, {0, 1, 0}), {0, 0, 1}));
        expect(near_to(rotate(about_z * about_x, {0, 1, 0}), rotate(about_z, rotate(about_x, {0, 1, 0})))) << "about x first, then about z";
        expect(near_to(rotate(conjugate(about_z) * about_z, {3, -2, 5}), {3, -2, 5}));
        expect(Quat::about({}, 1.0f) == Quat{}) << "no axis: no rotation";
        expect(near_to(dot(about_z, about_z), 1.0f));
        // Half-way between none and a quarter turn is an eighth; by the shorter arc whichever sign the end has.
        const Quat eighth = Quat::about({0, 0, 1}, quarter * 0.5f);
        const Quat half = mix(Quat{}, about_z, 0.5f), other = mix(Quat{}, Quat{-about_z.x, -about_z.y, -about_z.z, -about_z.w}, 0.5f);
        expect(near_to(rotate(half, {1, 0, 0}), rotate(eighth, {1, 0, 0})) && near_to(rotate(other, {1, 0, 0}), rotate(eighth, {1, 0, 0})));
    };

    "a matrix: columns, a column vector on the right; a product is the second, then the first; the rotation's matrix turns as the rotation does"_test = [] {
        constexpr Mat4 move = translation({1, 2, 3}), grow = scaling({2, 2, 2});
        static_assert(Mat4{} * move == move && move * Mat4{} == move);
        static_assert(move.at(3, 0) == 1 && move.at(3, 1) == 2 && move.at(3, 2) == 3, "the translation is the fourth column");
        static_assert(point(move * grow, {1, 1, 1}) == Vec3{3, 4, 5});
        static_assert(point(grow * move, {1, 1, 1}) == Vec3{4, 6, 8});
        static_assert(direction(move, {1, 0, 0}) == Vec3{1, 0, 0});
        static_assert(transposed(transposed(move)) == move && transposed(move).at(0, 3) == 1);
        const Quat turn = Quat::about({1, 2, -1}, 0.7f);
        for (const Vec3 probe : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0.3f, -2, 5}}) expect(near_to(direction(rotation(turn), probe), rotate(turn, probe)));
        const Transform placed{.translation = {4, 0, -1}, .rotation = turn, .scale = {1, 2, 3}};
        expect(near_to(point(placed.matrix(), {1, 1, 1}), placed.point({1, 1, 1}))) << "scaled, then turned, then moved";
    };

    "an inverse: of a placement, of a projection; none for a matrix that has none"_test = [] {
        const Mat4 placed = Transform{.translation = {4, 0, -1}, .rotation = Quat::about({1, 2, -1}, 0.7f), .scale = {1, 2, 3}}.matrix();
        const auto back = inverse(placed);
        expect(fatal(back.has_value()));
        expect(near_to(*back * placed, Mat4{}) && near_to(placed * *back, Mat4{}));
        const Mat4 lens = perspective(1.0f, 1.5f, 0.1f, 50.0f);
        const auto unlens = inverse(lens);
        expect(fatal(unlens.has_value()));
        expect(near_to(point(*unlens, point(lens, {0.3f, -0.2f, -7})), {0.3f, -0.2f, -7}, 1e-3f));
        static_assert(!inverse(scaling({1, 0, 1})).has_value());
        static_assert(inverse(translation({1, 2, 3})) == translation({-1, -2, -3}));
    };

    "a camera looks along −Z: what it looks at is straight ahead, what is to its right has x above 0, up is up"_test = [] {
        const Mat4 view = look_at({0, 2, 5}, {0, 2, 0}, {0, 1, 0});
        expect(near_to(point(view, {0, 2, 0}), {0, 0, -5}));
        expect(near_to(point(view, {1, 2, 0}), {1, 0, -5}) && near_to(point(view, {0, 3, 0}), {0, 1, -5}));
        const Mat4 turned = look_at({3, 0, 0}, {0, 0, 0}, {0, 1, 0});  // looking along −x
        expect(near_to(point(turned, {0, 0, 0}), {0, 0, -3}) && near_to(point(turned, {0, 0, -1}), {1, 0, -3})) << "−z of the world is to its right";
        expect(look_at({1, 1, 1}, {1, 1, 1}, {0, 1, 0}) == Mat4{} && look_at({0, 0, 0}, {0, 5, 0}, {0, 1, 0}) == Mat4{}) << "no line of sight, or up along it: no view";
    };

    "depth is 0 … 1: the near plane at 0 and the far at 1; reversed, near at 1 and what is far away toward 0; y up, x by the aspect"_test = [] {
        const Mat4 lens = perspective(quarter, 2.0f, 0.5f, 100.0f);
        expect(near_to(point(lens, {0, 0, -0.5f}).z, 0.0f) && near_to(point(lens, {0, 0, -100}).z, 1.0f, 1e-4f));
        // A quarter turn of view top to bottom: at distance 1 the top edge is at height tan(π/8).
        const float edge = std::tan(quarter * 0.5f);
        expect(near_to(point(lens, {0, edge, -1}).y, 1.0f) && near_to(point(lens, {2 * edge, 0, -1}).x, 1.0f)) << "the frame's edges are at ±1";
        const float nearer = point(lens, {0, 0, -1}).z, further = point(lens, {0, 0, -10}).z;
        expect(nearer < further);
        const Mat4 reversed = perspective_reversed(quarter, 2.0f, 0.5f);
        expect(near_to(point(reversed, {0, 0, -0.5f}).z, 1.0f) && near_to(point(reversed, {0, 0, -1e6f}).z, 0.0f, 1e-5f));
        expect(point(reversed, {0, 0, -1}).z > point(reversed, {0, 0, -10}).z);
        expect(near_to(point(reversed, {0, edge, -1}).y, 1.0f));
        constexpr Mat4 flat = orthographic(-2, 6, -1, 3, 1, 11);
        static_assert(point(flat, {-2, -1, -1}) == Vec3{-1, -1, 0} && point(flat, {6, 3, -11}) == Vec3{1, 1, 1});
    };

    "slerp: of length 1, both ends exact, the shorter arc, an even angular speed"_test = [] {
        const Quat from = Quat::about({1, 2, -1}, 0.4f), to = Quat::about({-2, 1, 3}, 2.6f);
        expect(slerp(from, to, 0.0f) == from && slerp(from, to, 1.0f) == aligned(to, from));
        const float whole = angle_between(from, to);
        expect(whole > 0 && whole <= 3.1415927f);
        // Sixty-four steps: each turns by the same angle, the sum is the whole, every one is of length 1.
        Quat previous = from;
        float sum = 0, least = 10, most = 0;
        for (int step = 1; step <= 64; ++step) {
            const Quat here = slerp(from, to, static_cast<float>(step) / 64.0f);
            expect(near_to(dot(here, here), 1.0f, 2e-7f));
            const float turned = angle_between(previous, here);
            least = std::min(least, turned), most = std::max(most, turned), sum += turned;
            previous = here;
        }
        expect(near_to(sum, whole, 2e-5f)) << sum << " of " << whole;
        expect(most - least < 2e-5f) << "even angular speed: " << least << " … " << most;
        // The shorter arc whichever sign the end is written with: −to is the same rotation, the same way.
        const Quat negated{-to.x, -to.y, -to.z, -to.w};
        for (const float share : {0.25f, 0.5f, 0.8f})
            expect(near_to(rotate(slerp(from, negated, share), {0.3f, 1, -2}), rotate(slerp(from, to, share), {0.3f, 1, -2})));
        // A quarter turn about z, halfway: an eighth, where the normalised mix is only close.
        const Quat eighth = slerp(Quat{}, Quat::about({0, 0, 1}, quarter), 0.5f);
        expect(near_to(rotate(eighth, {1, 0, 0}), {0.70710678f, 0.70710678f, 0}));
        expect(slerp(from, from, 0.3f) == normalized(from)) << "no arc: no motion";
    };

    "log and exp: each undoes the other; log is the axis times half the angle"_test = [] {
        const Quat turn = Quat::about({0, 3, 4}, 1.2f);
        const Vec3 half = log(turn);
        expect(near_to(half, Vec3{0, 0.6f * 0.6f, 0.8f * 0.6f}));
        const Quat back = exp(half);
        expect(near_to(dot(back, turn), 1.0f, 1e-6f));
        expect(log(Quat{}) == Vec3{} && exp(Vec3{}) == Quat{});
        expect(near_to(angle_between(exp(Vec3{0, 0, 3.1415927f * 0.5f}), Quat::about({0, 0, 1}, 3.1415927f)), 0.0f, 1e-5f));
    };

    "between: one direction taken to another by the least turn, about an axis square to both; opposite ones by half a turn; none for no direction"_test = [] {
        std::vector<Vec3> ways;
        for (int about = 0; about < 12; ++about)
            for (int up = -3; up <= 3; ++up) ways.push_back(rotate(Quat::about({0, 1, 0}, static_cast<float>(about) * 0.5f) * Quat::about({1, 0, 0}, static_cast<float>(up) * 0.5f), {0, 0, 1}));
        float off = 0, longer = 0;
        for (const Vec3 from : ways)
            for (const Vec3 to : ways) {
                const Quat turn = between(from * 3.0f, to * 0.2f);
                off = std::max(off, length(rotate(turn, from) - to));
                const float angle = std::atan2(length(cross(from, to)), dot(from, to));
                longer = std::max(longer, std::abs(angle_between(Quat{}, turn) - angle));
            }
        expect(off < 1e-6f && longer < 2e-6f) << off << longer;
        for (const Vec3 from : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}, normalized(Vec3{1, 2, 3}), normalized(Vec3{-3, 0.1f, 2})}) {
            expect(near_to(rotate(between(from, -from), from), -from, 1e-6f));
            // A hair off opposite: the turn is still that one.
            const Vec3 near = normalized(-from + normalized(Vec3{from.y, from.z, from.x}) * 1e-4f);
            expect(near_to(rotate(between(from, near), from), near, 1e-6f));
            expect(between(from, from) == Quat{});
        }
        expect(between({}, {1, 0, 0}) == Quat{} && between({1, 0, 0}, {}) == Quat{});
    };

    "squad: through its keys, of length 1, the angular velocity the same on both sides of a key"_test = [] {
        const std::array<Quat, 5> keys{Quat{}, Quat::about({0, 0, 1}, 0.9f), Quat::about({1, 1, 0}, 1.4f),
                                       Quat::about({0, 1, 0}, -0.7f), Quat::about({1, 0, 1}, 2.0f)};
        std::array<Quat, 5> controls{};
        for (std::size_t key = 0; key < keys.size(); ++key)
            controls[key] = squad_control(keys[key == 0 ? 0 : key - 1], keys[key], keys[key + 1 < keys.size() ? key + 1 : key]);
        const auto at = [&](double time) {  // a key a second
            const std::size_t index = std::min<std::size_t>(static_cast<std::size_t>(time), keys.size() - 2);
            return squad(keys[index], controls[index], controls[index + 1], keys[index + 1], static_cast<float>(time - static_cast<double>(index)));
        };
        for (std::size_t key = 0; key + 1 < keys.size(); ++key) {
            expect(at(static_cast<double>(key)) == keys[key]);
            expect(near_to(angle_between(at(static_cast<double>(key) + 0.999999), keys[key + 1]), 0.0f, 1e-4f));
        }
        // On either side of each inner key, the angular velocity (a vector) by a difference over 1/500 s.
        constexpr double step = 0.002;
        const auto velocity = [&](double from, double to) { return log(conjugate(at(from)) * aligned(at(to), at(from))) * static_cast<float>(2.0 / (to - from)); };
        for (const double key : {1.0, 2.0, 3.0}) {
            const Vec3 before = velocity(key - step, key), after = velocity(key, key + step);
            expect(length(before - after) < 0.02f * std::max(1.0f, length(after))) << "at key " << key << ": " << length(before) << " → " << length(after);
        }
        for (double time = 0; time < 4; time += 0.0625) {
            const Quat here = at(time);
            expect(near_to(dot(here, here), 1.0f, 2e-7f));
        }
    };

    "a rotation vector's change and the turn it makes: the turn read off two near rotations; each undoes the other"_test = [] {
        const Vec3 vector{0.7f, -1.1f, 0.4f}, change{0.3f, 0.2f, -0.5f};
        constexpr float step = 1e-3f;
        const Quat here = exp(vector * 0.5f), next = exp((vector + change * step) * 0.5f);
        const Vec3 measured = log(conjugate(here) * next) * (2.0f / step);
        expect(near_to(turn_of_change(vector, change), measured, 2e-3f));
        expect(near_to(change_of_turn(vector, turn_of_change(vector, change)), change, 1e-6f));
        expect(near_to(turn_of_change(Vec3{1e-5f, 0, 0}, change), change, 1e-5f)) << "at no rotation: the same";
    };

    "decompose: translation, rotation and scale back from a matrix; a mirror as a negative x scale; none for no placement"_test = [] {
        const Transform placed{.translation = {4, -1, 2.5f}, .rotation = Quat::about({1, 2, -1}, 2.3f), .scale = {1.5f, 0.25f, 3}};
        const auto parts = decompose(placed.matrix());
        expect(fatal(parts.has_value()));
        expect(near_to(parts->translation, placed.translation) && near_to(parts->scale, placed.scale, 2e-6f));
        expect(near_to(std::abs(dot(parts->rotation, placed.rotation)), 1.0f, 1e-6f));
        expect(near_to(parts->matrix(), placed.matrix(), 4e-6f));
        const Mat4 mirrored = placed.matrix() * scaling({1, -2, 1});
        const auto flipped = decompose(mirrored);
        expect(fatal(flipped.has_value()));
        expect(flipped->scale.x < 0 && near_to(flipped->matrix(), mirrored, 4e-6f));
        expect(!decompose(perspective(1.0f, 1.0f, 0.1f, 10.0f)).has_value() && !decompose(scaling({1, 0, 1})).has_value());
        expect(decompose(Mat4{})->rotation == Quat{} && decompose(Mat4{})->scale == Vec3{1, 1, 1});
    };

    "a placement's way: translation and scale by component, the rotation by slerp; both ends exact"_test = [] {
        const Transform from{.translation = {0, 0, 0}, .rotation = Quat{}, .scale = {1, 1, 1}};
        const Transform to{.translation = {2, 4, -6}, .rotation = Quat::about({0, 1, 0}, 1.5f), .scale = {3, 1, 0.5f}};
        expect(mix(from, to, 0.0f).matrix() == from.matrix() && mix(from, to, 1.0f).matrix() == to.matrix());
        const Transform half = mix(from, to, 0.5f);
        expect(near_to(half.translation, {1, 2, -3}) && near_to(half.scale, {2, 1, 0.75f}));
        expect(near_to(angle_between(half.rotation, Quat::about({0, 1, 0}, 0.75f)), 0.0f, 1e-5f));
    };

    "asin and acos: det's, the ends exact, NaN outside −1 … 1"_test = [] {
        expect(det::acos(1.0) == 0.0 && det::acos(-1.0) == det::pi && det::asin(1.0) == det::half_pi && det::asin(0.0) == 0.0);
        for (const double value : {-0.97, -0.5, 0.1, 0.5, 0.999999})
            expect(std::abs(det::acos(value) - std::acos(value)) < 1e-15 && std::abs(det::asin(value) - std::asin(value)) < 1e-15);
        expect(det::acos(1.5) != det::acos(1.5) && det::asin(-2.0) != det::asin(-2.0));
    };

    "what is built from an angle is the same bits everywhere: a rotation, a view, the two perspectives"_test = [] {
        const Mat4 turn = rotation(Quat::about({1, 2, 3}, 0.9f));
        const Mat4 clip = perspective(1.1f, 16.0f / 9.0f, 0.1f, 300.0f) * look_at({3, 4, 5}, {0, 1, 0}, {0, 1, 0}) * turn;
        const Mat4 reversed = perspective_reversed(0.8f, 4.0f / 3.0f, 0.05f);
        std::println("    linear {:016x} {:016x} {:016x}", bits(turn), bits(clip), bits(reversed));
        expect(eq(bits(turn), std::uint64_t{0xe4190449ec0b86bb}));
        expect(eq(bits(clip), std::uint64_t{0x4990148cfa6edf2e}));
        expect(eq(bits(reversed), std::uint64_t{0x6ce7b24fb31ff330}));
        // The trigonometric ways: slerp, squad and a decomposition.
        const Quat from = Quat::about({1, 2, -1}, 0.4f), to = Quat::about({-2, 1, 3}, 2.6f);
        const Quat inner = squad_control(Quat{}, from, to);
        mlibs::hash::Fnv1a hash;
        for (const Quat way : {slerp(from, to, 0.3f), squad(from, inner, to, to, 0.6f), decompose(look_at({3, 4, 5}, {0, 1, 0}, {0, 1, 0}) * turn * scaling({2, 1, 3}))->rotation, exp(log(to))})
            hash.f32(way.x), hash.f32(way.y), hash.f32(way.z), hash.f32(way.w);
        std::println("    rotations {:016x}", hash.value());
        expect(eq(hash.value(), std::uint64_t{0x16e85727310693f3}));
    };
}};
