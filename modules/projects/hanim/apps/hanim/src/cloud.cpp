module hanim.studio;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.math;
import mrender.particle;
import mrender.raster;
import :cloud;
import :lettering;

namespace hanim::studio {

namespace {

using mlibs::math::Vec3;
using mlibs::math::Vec4;
namespace det = mlibs::math::det;

constexpr double turn = 6.283185307179586;
// Numbers spread evenly whatever their count (the plastic number's sequence): a point's place on a form, the same point
// near the same place of every form.
constexpr double spread_a = 0.7548776662466927, spread_b = 0.5698402909980532;
double part(double value) noexcept { return value - std::floor(value); }
double unit(std::uint64_t key) noexcept { return static_cast<double>(mlibs::math::mix64(key) >> 11) * 0x1.0p-53; }

struct Placed {
    double a, b, u, v;  // evenly spread; from the seed
};
Placed of(std::uint32_t index, std::uint64_t seed) noexcept {
    const double number = static_cast<double>(index) + 0.5;
    return {part(number * spread_a), part(number * spread_b), unit(seed * 2654435761u + index * 2ull), unit(seed * 2654435761u + index * 2ull + 1)};
}
Vec3 at(double x, double y, double z) noexcept { return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)}; }

// Places along words: the pixels their outlines cover, drawn once at 256 pixels a line, one unit of height a line.
std::expected<std::vector<Vec3>, std::string> along(const FormSpec& spec, std::uint32_t count, std::uint64_t seed) {
    constexpr double size = 256;
    const auto set = lettering({.text = spec.data, .size = size, .weight = 700});
    if (!set) return std::unexpected(set.error());
    const auto path = mlibs::geom::parse_path_data(set->front().path);
    if (!path) return std::unexpected(path.error().message);
    float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    for (const auto& point : path->points) left = std::min(left, point.x), right = std::max(right, point.x), top = std::min(top, point.y), bottom = std::max(bottom, point.y);
    const int width = static_cast<int>(right - left) + 3, height = static_cast<int>(bottom - top) + 3;
    mrender::DisplayList list;
    mrender::Path shape;
    std::size_t next = 0;
    const auto point = [&] {
        const auto here = path->points[next++];
        return mlibs::geom::Point{here.x - left + 1, here.y - top + 1};
    };
    for (const mlibs::geom::PathVerb verb : path->verbs) switch (verb) {
        case mlibs::geom::PathVerb::move: shape.move_to(point()); break;
        case mlibs::geom::PathVerb::line: shape.line_to(point()); break;
        case mlibs::geom::PathVerb::quad: {
            const auto control = point();
            shape.quad_to(control, point());
            break;
        }
        case mlibs::geom::PathVerb::cubic: {
            const auto first = point(), second = point();
            shape.cubic_to(first, second, point());
            break;
        }
        case mlibs::geom::PathVerb::close: shape.close(); break;
        }
    list.fill_path(shape, mrender::FillRule::nonzero, mrender::Paint::solid({1, 1, 1, 1}));
    mrender::raster::Surface surface(width, height);
    mrender::CpuRenderer renderer;
    (void)renderer.render(list, surface, {}, {.background = mlibs::geom::Color{0, 0, 0, 0}});
    std::vector<std::pair<int, int>> covered;
    for (int x = 0; x < width; ++x)
        for (int y = 0; y < height; ++y)
            if (surface.row(y)[x].a > 127) covered.emplace_back(x, y);
    if (covered.empty()) return std::unexpected(std::string("the words cover nothing"));
    const double scale = spec.size.y / static_cast<double>(height);
    std::vector<Vec3> out(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        const Placed one = of(index, seed);
        const auto [x, y] = covered[std::min(covered.size() - 1, static_cast<std::size_t>(one.a * static_cast<double>(covered.size())))];
        out[index] = at((x + one.u - width / 2.0) * scale, (height / 2.0 - y - one.v) * scale, (one.b - 0.5) * 0.06 * spec.size.y);
    }
    return out;
}

}  // namespace

std::expected<Cloud::Form, std::string> Cloud::form_of(const FormSpec& spec, std::uint32_t count, std::uint64_t seed) {
    Form out{.spec = spec, .height = {}, .still = {}};
    using Kind = FormSpec::Kind;
    switch (spec.kind) {
    case Kind::character: return out;
    case Kind::text: {
        auto placed = along(spec, count, seed);
        if (!placed) return std::unexpected(placed.error());
        out.still = std::move(*placed);
        return out;
    }
    case Kind::surface: {
        auto height = math::function2_of(spec.data);
        if (!height) return std::unexpected(height.error().where);
        out.height = std::move(*height);
        if (spec.travel.x != 0 || spec.travel.y != 0) return out;
        break;
    }
    default: break;
    }
    out.still.resize(count);
    const double sides = spec.size.x * spec.size.y + spec.size.y * spec.size.z + spec.size.x * spec.size.z;
    for (std::uint32_t index = 0; index < count; ++index) {
        const Placed one = of(index, seed);
        Vec3& place = out.still[index];
        switch (spec.kind) {
        case Kind::sphere:
        case Kind::ball: {
            const double y = 1 - 2 * one.a, across = std::sqrt(std::max(0.0, 1 - y * y));
            // In a ball, evenly through it: the cube root by its logarithm.
            const double radius = spec.kind == Kind::sphere ? spec.radius : spec.radius * det::exp(det::log(std::max(one.u, 1e-9)) / 3);
            place = at(radius * across * det::cos(turn * one.b), radius * y, radius * across * det::sin(turn * one.b));
            break;
        }
        case Kind::torus: {
            const double round = turn * one.a, about = turn * one.b, out_to = spec.radius + spec.tube * det::cos(about);
            place = at(out_to * det::cos(round), spec.tube * det::sin(about), out_to * det::sin(round));
            break;
        }
        case Kind::ring: {
            const double radius = spec.radius + spec.tube * (one.b - 0.5);
            place = at(radius * det::cos(turn * one.a), 0, radius * det::sin(turn * one.a));
            break;
        }
        case Kind::box: {
            // A side by its area, one of the two that face each other, a place on it.
            const double which = one.u * sides, near = one.v < 0.5 ? -0.5 : 0.5, x = one.a - 0.5, y = one.b - 0.5;
            if (which < spec.size.x * spec.size.y) place = at(x * spec.size.x, y * spec.size.y, near * spec.size.z);
            else if (which < spec.size.x * spec.size.y + spec.size.y * spec.size.z) place = at(near * spec.size.x, x * spec.size.y, y * spec.size.z);
            else place = at(x * spec.size.x, near * spec.size.y, y * spec.size.z);
            break;
        }
        default: {
            const double x = spec.x.from + (spec.x.to - spec.x.from) * one.a, z = spec.z.from + (spec.z.to - spec.z.from) * one.b;
            place = at(x, out.height(x, z), z);
        }
        }
    }
    return out;
}

std::expected<Cloud, std::string> Cloud::make(const CloudSpec& spec) {
    Cloud out;
    out.spec_ = spec;
    if (spec.form.kind == FormSpec::Kind::character) out.bodies_.insert(spec.form.data);
    auto first = form_of(spec.form, spec.count, spec.seed);
    if (!first) return std::unexpected(first.error());
    out.first_ = std::move(*first);
    return out;
}

std::expected<void, std::string> Cloud::send(Flow flow) {
    if (flow.form.kind == FormSpec::Kind::character) bodies_.insert(flow.form.data);
    auto form = form_of(flow.form, spec_.count, spec_.seed);
    if (!form) return std::unexpected(form.error());
    flows_.emplace_back(std::move(flow), std::move(*form));
    return {};
}

void Cloud::place(const Form& form, double time, const mlibs::math::Mat4& world, const std::function<const Body*(std::string_view)>& body, std::vector<Vec3>& out) const {
    out.resize(spec_.count);
    if (form.spec.kind == FormSpec::Kind::character) {
        // On its triangles, each point by the area it has among them: where its pose has them now, in the world already.
        const Body* held = body(form.spec.data);
        if (!held || held->indices.empty()) return void(std::ranges::fill(out, Vec3{0, 0, 0}));
        std::vector<double> until;
        until.reserve(held->indices.size() / 3);
        double area = 0;
        for (std::size_t corner = 0; corner + 2 < held->indices.size(); corner += 3) {
            const Vec3 a = held->corners[held->indices[corner]], b = held->corners[held->indices[corner + 1]], c = held->corners[held->indices[corner + 2]];
            until.push_back(area += mlibs::math::length(mlibs::math::cross(b - a, c - a)));
        }
        for (std::uint32_t index = 0; index < spec_.count; ++index) {
            const Placed one = of(index, spec_.seed);
            const auto triangle = std::min(until.size() - 1, static_cast<std::size_t>(std::ranges::upper_bound(until, one.a * area) - until.begin())) * 3;
            const double root = std::sqrt(one.u);
            const auto first = static_cast<float>(1 - root), second = static_cast<float>(root * (1 - one.v)), third = static_cast<float>(root * one.v);
            out[index] = held->corners[held->indices[triangle]] * first + held->corners[held->indices[triangle + 1]] * second + held->corners[held->indices[triangle + 2]] * third;
        }
        return;
    }
    const bool still = !form.still.empty();
    for (std::uint32_t index = 0; index < spec_.count; ++index) {
        Vec3 place;
        if (still) {
            place = form.still[index];
        } else {
            const Placed one = of(index, spec_.seed);
            const FormSpec& spec = form.spec;
            const double x = spec.x.from + (spec.x.to - spec.x.from) * one.a, z = spec.z.from + (spec.z.to - spec.z.from) * one.b;
            place = at(x, form.height(x + spec.travel.x * time, z + spec.travel.y * time), z);
        }
        out[index] = mlibs::math::point(world, place);
    }
}

std::span<const mrender::particle::Particle> Cloud::points(double time, const mlibs::math::Mat4& world, Vec3 tint, const std::function<const Body*(std::string_view node)>& body) {
    // Only what is on its way is worked out: the last form reached, and those begun after it.
    std::size_t from = 0;
    const Form* reached = &first_;
    for (std::size_t index = 0; index < flows_.size(); ++index)
        if (time >= flows_[index].first.start + flows_[index].first.duration) reached = &flows_[index].second, from = index + 1;
    place(*reached, time, world, body, now_);
    std::vector<float> lit(spec_.count, 1.0f);
    const Vec3 middle = mlibs::math::point(world, Vec3{0, 0, 0});
    for (std::size_t index = from; index < flows_.size() && time >= flows_[index].first.start; ++index) {
        const Flow& flow = flows_[index].first;
        place(flows_[index].second, time, world, body, next_);
        float low = std::numeric_limits<float>::infinity(), high = -low;
        for (const Vec3& each : now_) low = std::min(low, each.y), high = std::max(high, each.y);
        const double through = flow.duration > 0 ? std::clamp((time - flow.start) / flow.duration, 0.0, 1.0) : 1.0;
        for (std::uint32_t point = 0; point < spec_.count; ++point) {
            // The top sets out first, a little by chance: a form comes apart along its height.
            const Placed one = of(point, spec_.seed);
            const double late = flow.sweep * (0.75 * (high > low ? (high - now_[point].y) / (high - low) : 0) + 0.25 * one.v);
            const double way = std::clamp((through - late) / std::max(1 - flow.sweep, 1e-6), 0.0, 1.0);
            const auto eased = static_cast<float>(flow.ease(way));
            Vec3 now = now_[point] + (next_[point] - now_[point]) * eased;
            const double swing = det::sin(way * turn / 2);
            if (flow.swirl != 0 && way > 0 && way < 1) {
                const double angle = flow.swirl * swing * swing * (0.4 + 1.2 * one.u), wide = 1 + 0.35 * std::abs(flow.swirl) * swing * one.v;
                const double x = (now.x - middle.x) * wide, z = (now.z - middle.z) * wide, cosine = det::cos(angle), sine = det::sin(angle);
                now = at(middle.x + x * cosine - z * sine, now.y + flow.swirl * 0.15 * swing * (one.b - 0.5), middle.z + x * sine + z * cosine);
            }
            now_[point] = now;
            lit[point] += static_cast<float>(1.5 * swing);  // brighter on its way
        }
    }
    // How far along its colours' direction each is, from the first to the last.
    const auto way = at(spec_.along.x, spec_.along.y, spec_.along.z);
    const auto reach = [&](const Vec3& each) { return each.x * way.x + each.y * way.y + each.z * way.z; };
    float low = std::numeric_limits<float>::infinity(), high = -low;
    for (const Vec3& each : now_) low = std::min(low, reach(each)), high = std::max(high, reach(each));
    out_.resize(spec_.count);
    constexpr std::size_t steps = 128;
    std::array<Vec3, steps + 1> colours;  // from each to the next through OKLab
    for (std::size_t step = 0; step < colours.size(); ++step) {
        const double through = static_cast<double>(step) / steps * static_cast<double>(spec_.colors.size() - 1);
        const auto from_color = std::min(static_cast<std::size_t>(through), spec_.colors.size() - 2);
        const Rgba mixed = hanim::lerp(spec_.colors[from_color], spec_.colors[from_color + 1], through - static_cast<double>(from_color));
        colours[step] = at(srgb_to_linear(mixed.r), srgb_to_linear(mixed.g), srgb_to_linear(mixed.b));
    }
    const auto light = static_cast<float>(spec_.light);
    for (std::uint32_t point = 0; point < spec_.count; ++point) {
        const float along = high > low ? (reach(now_[point]) - low) / (high - low) : 0.5f;
        const Vec3 colour = colours[static_cast<std::size_t>(std::clamp(along, 0.0f, 1.0f) * steps)];
        const float bright = light * lit[point];
        out_[point] = {.at = now_[point], .size = static_cast<float>(spec_.size), .colour = {colour.x * tint.x * bright, colour.y * tint.y * bright, colour.z * tint.z * bright, 1}, .turn = 0, .id = point};
    }
    return out_;
}

}  // namespace hanim::studio
