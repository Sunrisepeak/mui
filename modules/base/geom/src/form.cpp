module mlibs.geom.api;

import std;
import mlibs.math;

namespace mlibs::geom {

namespace {

namespace det = mlibs::math::det;
constexpr double turn = 6.283185307179586;

double dot(Vec3d one, Vec3d other) noexcept { return one.x * other.x + one.y * other.y + one.z * other.z; }
double length(Vec3d vector) noexcept { return std::sqrt(dot(vector, vector)); }
Vec3d scaled(Vec3d vector, Vec3d by) noexcept { return {vector.x * by.x, vector.y * by.y, vector.z * by.z}; }
Vec3d divided(Vec3d vector, Vec3d by) noexcept { return {vector.x / by.x, vector.y / by.y, vector.z / by.z}; }
Vec3d rotated(const mlibs::math::Quat& by, Vec3d vector) noexcept {
    // q v q⁻¹, in doubles.
    const Vec3d axis{by.x, by.y, by.z};
    const auto cross = [](Vec3d one, Vec3d other) { return Vec3d{one.y * other.z - one.z * other.y, one.z * other.x - one.x * other.z, one.x * other.y - one.y * other.x}; };
    const Vec3d twice = cross(axis, vector) * 2.0;
    return vector + twice * static_cast<double>(by.w) + cross(axis, twice);
}

// Whether its faces go round: their first number at 0 and at 1 is one place.
bool round(Form form) noexcept { return form == Form::sphere || form == Form::cylinder; }

struct Place {
    Vec3d at, out, along;  // on the unit form: the place, the way its face looks, the way its first number goes
};
// A round number's cosine and sine, exact at the quarters: the seam and the poles are one place bit for bit.
std::pair<double, double> circle(double share) noexcept {
    share -= std::floor(share);
    const double quarters = share * 4;
    if (quarters == std::floor(quarters)) {
        constexpr std::array<std::pair<double, double>, 4> exact{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
        return exact[static_cast<std::size_t>(quarters) % 4];
    }
    return {det::cos(turn * share), det::sin(turn * share)};
}
Place place_of(Form form, int face, std::pair<double, double> about, std::pair<double, double> down, double u, double v) noexcept {
    const auto [cosine, sine] = about;
    switch (form) {
    case Form::sphere: {
        // `down` from the pole: the second number is half a turn.
        const Vec3d out{down.second * cosine, down.first, -down.second * sine};
        return {out * 0.5, out, {-sine, 0, -cosine}};
    }
    case Form::cylinder: {
        if (face == 0) return {{0.5 * cosine, 0.5 - v, -0.5 * sine}, {cosine, 0, -sine}, {-sine, 0, -cosine}};
        const double side = face == 1 ? 1 : -1;
        return {{0.5 * v * cosine, 0.5 * side, -0.5 * v * sine}, {0, side, 0}, {1, 0, 0}};
    }
    case Form::sheet: return {{u - 0.5, 0, v - 0.5}, {0, 1, 0}, {1, 0, 0}};
    case Form::box: break;
    }
    // A box's six: +x −x +y −y +z −z, each looked at from outside with its first number to the right.
    constexpr std::array<Vec3d, 6> outs{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    constexpr std::array<Vec3d, 6> rights{{{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}}};
    constexpr std::array<Vec3d, 6> downs{{{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}}};
    const auto which = static_cast<std::size_t>(face);
    return {outs[which] * 0.5 + rights[which] * (u - 0.5) + downs[which] * (v - 0.5), outs[which], rights[which]};
}
std::pair<double, double> about_of(Form form, double u) noexcept { return round(form) ? circle(u) : std::pair{1.0, 0.0}; }
std::pair<double, double> down_of(Form form, double v) noexcept { return form == Form::sphere ? circle(v * 0.5) : std::pair{1.0, 0.0}; }
Place place_at(Form form, int face, double u, double v) noexcept { return place_of(form, face, about_of(form, u), down_of(form, v), u, v); }
// How much a form's faces bend along each of their numbers at most (the second derivative's length, on the unit form):
// what tells how far a flat patch is from it.
std::pair<double, double> bend_of(Form form) noexcept {
    if (form == Form::sphere) return {turn * turn * 0.5, turn * turn * 0.125};
    if (form == Form::cylinder) return {turn * turn * 0.5, 0};
    return {0, 0};
}

// A half of a half … of one, no more than `wanted`.
double halving(double wanted) noexcept {
    double step = 1;
    while (step > wanted && step > 0x1p-50) step *= 0.5;
    return step;
}

// Places from 0 to 1 closer and closer to `about`, the nearest `step` from it and each next four times as far: for a flat
// way, where a cut shows nothing and only keeps the corners about a place no further off than it is from the eye.
std::vector<double> closing_on(double about, double step) {
    std::vector<double> out{0, 1};
    if (step >= 0.5) return out;
    about = std::clamp(std::round(about / step) * step, 0.0, 1.0);
    out.push_back(about);
    for (double far = step; far < 1; far *= 4)
        for (const double at : {about - far, about + far})
            if (at > 0 && at < 1) out.push_back(at);
    std::ranges::sort(out);
    const auto same = std::ranges::unique(out);
    out.erase(same.begin(), same.end());
    return out;
}

// Places from 0 to 1 every `coarse`, and every `fine` from `from` to `to` (past 1: once round again).
std::vector<double> finer_in(double coarse, double fine, double from, double to) {
    std::vector<double> out;
    for (double at = 0; at <= 1; at += coarse) out.push_back(at);
    if (fine < coarse) {
        const double first = std::floor(from / (16 * fine)) * 16, last = std::min(std::ceil(to / (16 * fine)) * 16, first + 1 / fine);
        for (double count = first; count <= last; ++count) {
            const double at = count * fine;
            out.push_back(at > 1 ? at - 1 : at);
        }
    }
    std::ranges::sort(out);
    const auto same = std::ranges::unique(out);
    out.erase(same.begin(), same.end());
    return out;
}

// What of a round form's one bent face a view has and the form does not itself hide: how near it comes, and from where to where of its two numbers.
struct Seen {
    double                                 near = std::numeric_limits<double>::infinity();
    std::vector<std::pair<double, double>> about;               // each from … to
    double                                 above = 1, below = 0;  // of the second number
};
void look(Form form, const Asked& asked, Vec3d eye, double large, double u, double v, double wide, double tall, int depth, Seen& out) {
    const auto [bend_u, bend_v] = bend_of(form);
    const double stands_out = (bend_u * wide * wide + bend_v * tall * tall) / 16;  // beyond the nine places, on the unit form
    std::array<Vec3d, 9> places;
    double toward = -1;
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column) {
            const Vec3d at = place_at(form, 0, u + wide * 0.5 * column, v + tall * 0.5 * row).at;
            toward = std::max(toward, form == Form::sphere ? dot(at, eye) : at.x * eye.x + at.z * eye.z);
            places[static_cast<std::size_t>(row * 3 + column)] = rotated(asked.turn, scaled(at, asked.size));
        }
    // What faces away from the eye the form itself hides: a place q of a ball (of a post, its x and z) faces the eye e where
    // q·e > ¼, both on the unit form.
    if (toward + stands_out * (form == Form::sphere ? length(eye) : std::hypot(eye.x, eye.z)) < 0.25) return;
    const Vec3d middle = places[4];
    double radius = 0;
    for (const Vec3d& place : places) radius = std::max(radius, length(place - middle));
    radius = (radius + large * stands_out) * 1.001;
    if (std::ranges::any_of(asked.bounds, [&](const Bounding& side) { return dot(side.inward, middle) + side.offset < -radius; })) return;
    const double away = length(middle - asked.eye);
    if (radius > 0.2 * away && radius > 0.25 * asked.nearest && depth < 50) {
        // Too large a part, seen from there, to say one thing of: its quarters (its halves, where it is long).
        const bool across = wide * std::sqrt(bend_u) >= 0.5 * tall * std::sqrt(bend_v) || bend_v == 0, along = bend_v > 0 ? !across || tall * std::sqrt(bend_v) >= 0.5 * wide * std::sqrt(bend_u) : length(places[7] - places[1]) >= 0.5 * length(places[5] - places[3]);
        const int columns = across ? 2 : 1, rows = along ? 2 : 1;
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column) look(form, asked, eye, large, u + wide / columns * column, v + tall / rows * row, wide / columns, tall / rows, depth + 1, out);
        return;
    }
    out.near = std::min(out.near, std::max(away - radius, asked.nearest));
    out.about.emplace_back(u, u + wide);
    out.above = std::min(out.above, v), out.below = std::max(out.below, v + tall);
}
// The one stretch round a form that holds all of `parts`: what the widest gap between them leaves.
std::pair<double, double> stretch(std::vector<std::pair<double, double>> parts) {
    std::ranges::sort(parts);
    double reached = parts.front().second, widest = 0, after = parts.front().first;
    for (const auto& [begin, end] : parts) {
        if (begin - reached > widest) widest = begin - reached, after = begin;
        reached = std::max(reached, end);
    }
    // The gap over the seam: from the last of them to the first, once round.
    if (parts.front().first + 1 - reached >= widest) return {parts.front().first, reached};
    return {after, after + 1 - widest};
}

}  // namespace

Cuts cuts_for(Form form, const Asked& asked) {
    Cuts out;
    const Vec3d extent{std::abs(asked.size.x), std::abs(asked.size.y), std::abs(asked.size.z)};
    const double large = std::max({extent.x, extent.y, extent.z}), reach = length(asked.size) / 2, away = length(asked.eye) - reach;
    // One that is not large in the picture is cut alike all over: its cuts are few, and do for all of its kind.
    constexpr double large_in_picture = 1024;
    out.own = !(away > 0 && asked.pixels * reach <= large_in_picture * away);
    for (std::vector<double>& one : out.at) one = {0, 1};
    // How far the mesh may be from a form of size 1, seen from `near`; and the step of a number that leaves it so: a flat
    // piece `step` long is at most bend × step² ÷ 8 from the shape. A ball bends both ways, and has half for each.
    const auto step_for = [&](double bend, double near, double share) { return bend > 0 ? std::sqrt(share * asked.apart * near / (std::max(asked.pixels, 1e-12) * large * bend)) : 1.0; };
    const auto [bend_u, bend_v] = bend_of(form);
    const double share = bend_v > 0 ? 4 : 8;
    constexpr double coarse_u = 1.0 / 16, coarse_v = 1.0 / 8;
    if (!out.own) {
        const double near = std::max(away, asked.nearest);
        if (bend_u > 0) out.at[0] = finer_in(coarse_u, halving(step_for(bend_u, near, share)), 0, 1);
        if (bend_v > 0) out.at[1] = finer_in(coarse_v, halving(step_for(bend_v, near, share)), 0, 1);
        return out;
    }
    // The eye in the form's own axes, the form 1 across.
    const Vec3d eye = divided(rotated({-asked.turn.x, -asked.turn.y, -asked.turn.z, asked.turn.w}, asked.eye), asked.size);
    const auto held = [](double value) { return std::clamp(value, -0.5, 0.5); };
    Vec3d nearest{held(eye.x), held(eye.y), held(eye.z)};
    if (bend_u > 0) {
        Seen seen;
        for (int column = 0; column < 8; ++column)
            for (int row = 0; row < 4; ++row) look(form, asked, eye, large, column / 8.0, row / 4.0, 1.0 / 8, 1.0 / 4, 0, seen);
        if (seen.about.empty()) {  // none of it is in the view: as few cuts as it is a form with
            out.at[0] = finer_in(coarse_u, coarse_u, 0, 1);
            if (bend_v > 0) out.at[1] = finer_in(coarse_v, coarse_v, 0, 1);
        } else {
            const auto [from, to] = stretch(std::move(seen.about));
            // Toward a ball's poles its rounds are small: how much they stand out goes with the square of how far off the pole.
            double widest = 1;
            if (bend_v > 0) widest = seen.above <= 0.5 && seen.below >= 0.5 ? 1 : std::max(circle(seen.above * 0.5).second, circle(seen.below * 0.5).second);
            out.at[0] = finer_in(coarse_u, halving(step_for(bend_u * widest * widest, seen.near, share)), from, to);
            if (bend_v > 0) out.at[1] = finer_in(coarse_v, halving(step_for(bend_v, seen.near, share)), seen.above, seen.below);
        }
    }
    if (form == Form::sphere) {
        const double off = length(eye);
        if (off > 0) nearest = eye * (0.5 / off);
    } else if (form == Form::cylinder) {
        const double off = std::hypot(eye.x, eye.z);
        if (off > 0.5) nearest.x = eye.x * (0.5 / off), nearest.z = eye.z * (0.5 / off);
        else nearest.x = eye.x, nearest.z = eye.z;
    }
    const double near = std::max(length(scaled(eye - nearest, asked.size)), asked.nearest);
    const auto close = [&](double about, double across) { return closing_on(about, halving(across > 0 ? near / across : 1)); };
    if (form == Form::box || form == Form::sheet) {
        out.at[0] = close(nearest.x + 0.5, extent.x), out.at[2] = close(nearest.z + 0.5, extent.z);
        if (form == Form::box) out.at[1] = close(nearest.y + 0.5, extent.y);
    } else if (form == Form::cylinder) {
        out.at[1] = close(0.5 - nearest.y, extent.y), out.at[2] = close(2 * std::hypot(nearest.x, nearest.z), std::max(extent.x, extent.z) / 2);
    }
    // The middle: that place, as closely as a step of the cuts has it, so that it moves no more often than they do.
    const double step = halving(near / large);
    const auto whole = [&](double value) { return std::round(value / step) * step; };
    out.middle = rotated(asked.turn, scaled(Vec3d{whole(nearest.x), whole(nearest.y), whole(nearest.z)}, asked.size));
    return out;
}

ClusteredMesh mesh_of(Form form, const Cuts& cuts, Vec3d size, mlibs::math::Quat turned_by) {
    Mesh mesh;
    std::vector<std::uint32_t> runs, parts;
    // A mirrored size turns every triangle over: given the other way round, they face out again.
    const bool mirrored = size.x * size.y * size.z < 0;
    const auto backwards = [](const std::vector<double>& cut) {
        std::vector<double> out;
        for (const double at : std::views::reverse(cut)) out.push_back(1 - at);
        return out;
    };
    const auto lay = [&](int face, const std::vector<double>& across, const std::vector<double>& along) {
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        std::vector<std::pair<double, double>> about, down;
        for (const double u : across) about.push_back(about_of(form, u));
        for (const double v : along) down.push_back(down_of(form, v));
        for (std::size_t row = 0; row < along.size(); ++row)
            for (std::size_t column = 0; column < across.size(); ++column) {
                const Place place = place_of(form, face, about[column], down[row], across[column], along[row]);
                const Vec3d out = rotated(turned_by, divided(place.out, size)), side = rotated(turned_by, scaled(place.along, size));
                const Vec3 tangent = mlibs::math::normalized(mlibs::math::narrowed(side * (1 / std::max(length(side), 1e-300))));
                mesh.positions.push_back(mlibs::math::narrowed(rotated(turned_by, scaled(place.at, size)) - cuts.middle));
                mesh.normals.push_back(mlibs::math::normalized(mlibs::math::narrowed(out * (1 / std::max(length(out), 1e-300)))));
                mesh.tangents.push_back({tangent.x, tangent.y, tangent.z, mirrored ? -1.0f : 1.0f});
                mesh.uvs.push_back({static_cast<float>(across[column]), static_cast<float>(along[row])});
            }
        const auto stride = static_cast<std::uint32_t>(across.size());
        const auto triangle = [&](std::uint32_t one, std::uint32_t two, std::uint32_t three) {
            const Vec3 a = mesh.positions[one], b = mesh.positions[two], c = mesh.positions[three];
            if (a == b || b == c || c == a) return 0u;  // at a pole, or an end's middle: no area
            for (const std::uint32_t index : mirrored ? std::array{one, three, two} : std::array{one, two, three}) mesh.indices.push_back(index);
            return 1u;
        };
        // An end's first number goes round as it is seen from above: the lower one is seen from below.
        const bool turned = form == Form::cylinder && face == 2;
        // Clusters of 7 × 7 pieces: near each other, and few enough triangles.
        constexpr std::uint32_t block = 7;
        const auto rows = static_cast<std::uint32_t>(along.size()) - 1, columns = stride - 1;
        for (std::uint32_t top = 0; top < rows; top += block)
            for (std::uint32_t left = 0; left < columns; left += block) {
                std::uint32_t count = 0;
                for (std::uint32_t row = top; row < std::min(top + block, rows); ++row)
                    for (std::uint32_t column = left; column < std::min(left + block, columns); ++column) {
                        const std::uint32_t corner = first + row * stride + column;
                        const std::array<std::uint32_t, 4> four{corner, corner + stride, corner + stride + 1, corner + 1};
                        if (turned) count += triangle(four[0], four[3], four[1]) + triangle(four[3], four[2], four[1]);
                        else count += triangle(four[0], four[1], four[3]) + triangle(four[3], four[1], four[2]);
                    }
                if (count) runs.push_back(count), parts.push_back(static_cast<std::uint32_t>(face));
            }
    };
    switch (form) {
    case Form::sphere: lay(0, cuts.at[0], cuts.at[1]); break;
    case Form::cylinder: lay(0, cuts.at[0], cuts.at[1]), lay(1, cuts.at[0], cuts.at[2]), lay(2, cuts.at[0], cuts.at[2]); break;
    case Form::sheet: lay(0, cuts.at[0], cuts.at[2]); break;
    case Form::box: {
        // Each face by the axes its two numbers go along, one of them the other way on some.
        const std::array ways{&cuts.at[0], &cuts.at[1], &cuts.at[2]};
        const auto x = *ways[0], y_down = backwards(*ways[1]), z = *ways[2], x_back = backwards(x), z_back = backwards(z);
        lay(0, z_back, y_down), lay(1, z, y_down), lay(2, x, z), lay(3, x, z_back), lay(4, x, y_down), lay(5, x_back, y_down);
        break;
    }
    }
    ClusteredMesh out = clustered(std::move(mesh), runs).value_or(ClusteredMesh{});
    for (std::size_t which = 0; which < out.clusters.size(); ++which) out.clusters[which].part = parts[which];
    return out;
}

namespace {

// A form's mesh, with where it was cut and how the form stood.
struct CutForm final : Drawn {
    Cuts              cuts;
    Vec3d             size{1, 1, 1};
    mlibs::math::Quat turn;
};

class FormShape final : public Shape {
public:
    explicit FormShape(Form form) : form_(form) {}
    Box3 bounds() const override { return form_ == Form::sheet ? Box3{{-0.5f, 0, -0.5f}, {0.5f, 0, 0.5f}} : Box3{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}}; }
    std::shared_ptr<const Drawn> drawn_for(const Asked& asked, std::shared_ptr<const Drawn> before) const override {
        Cuts cuts = cuts_for(form_, asked);
        if (cuts.own) {
            // (Only what this shape made is `own` and its maker's: `before` is of the shape it is given back to.)
            if (const auto* last = before && before->own ? static_cast<const CutForm*>(before.get()) : nullptr; last && last->cuts == cuts && last->size == asked.size && last->turn == asked.turn) return before;
            return made(std::move(cuts), asked.size, asked.turn);
        }
        // One for every form of this kind cut alike: there are no more of them than halvings.
        const std::scoped_lock lock(mutex_);
        for (const auto& one : alike_)
            if (one->cuts == cuts) return one;
        return alike_.emplace_back(made(std::move(cuts), {1, 1, 1}, {}));
    }
    std::string part_name(std::uint32_t part) const override {
        constexpr std::array<std::string_view, 6> box{"right", "left", "top", "bottom", "front", "back"};
        constexpr std::array<std::string_view, 3> post{"side", "top", "bottom"};
        if (form_ == Form::box && part < box.size()) return std::string(box[part]);
        if (form_ == Form::cylinder && part < post.size()) return std::string(post[part]);
        return {};
    }

private:
    std::shared_ptr<const CutForm> made(Cuts cuts, Vec3d size, mlibs::math::Quat turn) const {
        auto out = std::make_shared<CutForm>();
        out->mesh = mesh_of(form_, cuts, size, turn);
        out->bounds = geom::bounds(out->mesh.mesh);
        out->middle = cuts.middle, out->own = cuts.own;
        out->size = size, out->turn = turn, out->cuts = std::move(cuts);
        return out;
    }

    Form                                                form_;
    mutable std::mutex                                  mutex_;
    mutable std::vector<std::shared_ptr<const CutForm>> alike_;
};

class MeshShape final : public Shape {
public:
    explicit MeshShape(const ClusteredMesh& mesh) {
        auto made = std::make_shared<Drawn>();
        made->mesh = mesh;
        made->bounds = geom::bounds(mesh.mesh);
        drawn_ = std::move(made);
    }
    Box3 bounds() const override { return drawn_->bounds; }
    std::shared_ptr<const Drawn> drawn_for(const Asked&, std::shared_ptr<const Drawn>) const override { return drawn_; }

private:
    std::shared_ptr<const Drawn> drawn_;
};

}  // namespace

std::shared_ptr<const Shape> shape_of(Form form) {
    static const std::array<std::shared_ptr<const Shape>, 4> once{std::make_shared<FormShape>(Form::box), std::make_shared<FormShape>(Form::sphere), std::make_shared<FormShape>(Form::cylinder),
                                                                  std::make_shared<FormShape>(Form::sheet)};
    return once[static_cast<std::size_t>(form) % once.size()];
}
std::shared_ptr<const Shape> shape_of(const ClusteredMesh& mesh) { return std::make_shared<MeshShape>(mesh); }

}  // namespace mlibs::geom
