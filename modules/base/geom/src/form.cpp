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
Vec3d rotated(const mlibs::math::Quat& by, Vec3d vector) noexcept {
    // q v q⁻¹, in doubles.
    const Vec3d axis{by.x, by.y, by.z};
    const auto cross = [](Vec3d one, Vec3d other) { return Vec3d{one.y * other.z - one.z * other.y, one.z * other.x - one.x * other.z, one.x * other.y - one.y * other.x}; };
    const Vec3d twice = cross(axis, vector) * 2.0;
    return vector + twice * static_cast<double>(by.w) + cross(axis, twice);
}

int faces_of(Form form) noexcept { return form == Form::box ? 6 : form == Form::cylinder ? 3 : 1; }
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
// what tells how far a flat piece is from it.
std::pair<double, double> bend_of(Form form) noexcept {
    if (form == Form::sphere) return {turn * turn * 0.5, turn * turn * 0.125};
    if (form == Form::cylinder) return {turn * turn * 0.5, 0};
    return {0, 0};
}

// The part of a face the view has, and how near it comes to the eye.
struct Found {
    Piece  piece;
    double near = std::numeric_limits<double>::infinity();
};

std::optional<Found> found_on(const Formed& formed, int face, const Asked& asked) {
    constexpr int cells = 16;
    const double large = std::max({std::abs(formed.size.x), std::abs(formed.size.y), std::abs(formed.size.z)});
    const auto [bend_u, bend_v] = bend_of(formed.form);
    Found out;
    out.piece.face = static_cast<std::uint8_t>(face);
    Piece& part = out.piece;
    for (int step = 0; step < 48; ++step) {
        const double wide = (part.u_to - part.u_from) / cells, tall = (part.v_to - part.v_from) / cells;
        std::array<std::array<Vec3d, cells * 2 + 1>, cells * 2 + 1> places;
        std::array<std::pair<double, double>, cells * 2 + 1> about, down;
        for (int half = 0; half <= cells * 2; ++half) about[static_cast<std::size_t>(half)] = about_of(formed.form, part.u_from + wide * 0.5 * half), down[static_cast<std::size_t>(half)] = down_of(formed.form, part.v_from + tall * 0.5 * half);
        for (int row = 0; row <= cells * 2; ++row)
            for (int column = 0; column <= cells * 2; ++column)
                places[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] =
                    rotated(formed.turn, scaled(place_of(formed.form, face, about[static_cast<std::size_t>(column)], down[static_cast<std::size_t>(row)], part.u_from + wide * 0.5 * column, part.v_from + tall * 0.5 * row).at, formed.size));
        // What a cell may stand out beyond the nine places looked at.
        const double beyond = large * (bend_u * wide * wide + bend_v * tall * tall) / 16;
        std::array<bool, cells> columns{}, rows{};
        double near = std::numeric_limits<double>::infinity();
        for (int row = 0; row < cells; ++row)
            for (int column = 0; column < cells; ++column) {
                const Vec3d middle = places[static_cast<std::size_t>(row * 2 + 1)][static_cast<std::size_t>(column * 2 + 1)];
                double radius = 0;
                for (int down = 0; down <= 2; ++down)
                    for (int across = 0; across <= 2; ++across) radius = std::max(radius, length(places[static_cast<std::size_t>(row * 2 + down)][static_cast<std::size_t>(column * 2 + across)] - middle));
                radius = (radius + beyond) * 1.001;
                if (std::ranges::any_of(asked.bounds, [&](const Side& side) { return dot(side.inward, middle) + side.offset < -radius; })) continue;
                columns[static_cast<std::size_t>(column)] = rows[static_cast<std::size_t>(row)] = true;
                near = std::min(near, length(middle - asked.eye) - radius);
            }
        out.near = std::max(near, asked.nearest);
        if (!std::ranges::contains(columns, true)) return std::nullopt;
        // The columns that hold them all: round a whole form, those after the widest gap, wherever it is.
        int first = 0, count = cells;
        if (round(formed.form) && part.u_to - part.u_from >= 1) {
            int widest = 0;
            for (int start = 0; start < cells; ++start) {
                int gap = 0;
                while (gap < cells && !columns[static_cast<std::size_t>((start + gap) % cells)]) ++gap;
                if (gap > widest) widest = gap, first = (start + gap) % cells;
            }
            count = cells - widest;
        } else {
            while (!columns[static_cast<std::size_t>(first)]) ++first;
            int last = cells - 1;
            while (!columns[static_cast<std::size_t>(last)]) --last;
            count = last - first + 1;
        }
        int top = 0, bottom = cells - 1;
        while (!rows[static_cast<std::size_t>(top)]) ++top;
        while (!rows[static_cast<std::size_t>(bottom)]) --bottom;
        // Less than half of it either way: looked at again more closely; else this is the part.
        if (count > cells / 2 && bottom - top + 1 > cells / 2) return out;
        const double from = part.u_from + wide * first, above = part.v_from + tall * top;
        if (count <= cells / 2) part.u_to = from + wide * count, part.u_from = from;
        if (bottom - top + 1 <= cells / 2) part.v_to = above + tall * (bottom - top + 1), part.v_from = above;
    }
    return out;
}

}  // namespace

Pieces pieces_for(const Formed& formed, const Asked& asked) {
    Pieces out;
    const double large = std::max({std::abs(formed.size.x), std::abs(formed.size.y), std::abs(formed.size.z)});
    double step_u = 1.0 / 16, step_v = 1;
    out.whole = true;
    // One that is not large in the picture is wanted whole, wherever the view ends: its pieces are few.
    const double reach = length(formed.size) / 2, away = length(asked.eye) - reach;
    constexpr double large_in_picture = 1024;
    const bool small = away > 0 && asked.pixels * reach <= large_in_picture * away;
    const auto [bend_u, bend_v] = bend_of(formed.form);
    for (int face = 0; face < faces_of(formed.form); ++face) {
        const auto found = small ? std::optional(Found{.piece = {.face = static_cast<std::uint8_t>(face)}, .near = std::max(away, asked.nearest)}) : found_on(formed, face, asked);
        if (!found) {
            out.whole = false;
            continue;
        }
        // A flat piece as long as `step` of its number is at most bend × step² ÷ 8 from the shape: the two ways share what
        // is allowed, and each is a half of a half … of the whole.
        const double allowed = asked.apart * found->near / std::max(asked.pixels, 1e-12) / std::max(large, 1e-300);
        const double share = bend_v > 0 ? 2 : 8;  // both ways bent, they add up (and what they do together with them)
        const auto halved = [&](double bend, double from) {
            double step = from;
            while (bend * step * step > share * allowed && step > 0x1p-50) step *= 0.5;
            return step;
        };
        if (bend_u > 0) step_u = std::min(step_u, halved(bend_u, 1.0 / 16));
        if (bend_v > 0) step_v = std::min(step_v, halved(bend_v, 1.0 / 8));
        const Piece& part = found->piece;
        out.whole = out.whole && part.u_from == 0 && part.u_to == 1 && part.v_from == 0 && part.v_to == 1;
        out.seen.push_back(part);
    }
    // One step for every face, so that where two meet they share their corners.
    Vec3d sum;
    for (Piece& part : out.seen) {
        constexpr double most = 2048;
        if (bend_u > 0) {
            part.u_from = std::floor(part.u_from / step_u) * step_u, part.u_to = std::ceil(part.u_to / step_u) * step_u;
            part.across = static_cast<std::uint32_t>(std::clamp(std::round((part.u_to - part.u_from) / step_u), 1.0, most));
        }
        if (bend_v > 0) {
            part.v_from = std::floor(part.v_from / step_v) * step_v, part.v_to = std::ceil(part.v_to / step_v) * step_v;
            part.along = static_cast<std::uint32_t>(std::clamp(std::round((part.v_to - part.v_from) / step_v), 1.0, most));
        }
        sum = sum + rotated(formed.turn, scaled(place_at(formed.form, part.face, (part.u_from + part.u_to) / 2, (part.v_from + part.v_to) / 2).at, formed.size));
    }
    if (!out.whole && !out.seen.empty()) out.middle = sum * (1.0 / static_cast<double>(out.seen.size()));
    return out;
}

ClusteredMesh mesh_of(const Formed& formed, const Pieces& pieces) {
    Mesh mesh;
    std::vector<std::uint32_t> runs;
    // A mirrored size turns every triangle over: given the other way round, they face out again.
    const bool mirrored = formed.size.x * formed.size.y * formed.size.z < 0;
    const Vec3d back{1 / formed.size.x, 1 / formed.size.y, 1 / formed.size.z};
    std::vector<std::pair<double, double>> about, down;
    for (const Piece& part : pieces.seen) {
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        about.clear(), down.clear();
        const double wide = (part.u_to - part.u_from) / part.across, tall = (part.v_to - part.v_from) / part.along;
        for (std::uint32_t column = 0; column <= part.across; ++column) about.push_back(about_of(formed.form, part.u_from + wide * column));
        for (std::uint32_t row = 0; row <= part.along; ++row) down.push_back(down_of(formed.form, part.v_from + tall * row));
        for (std::uint32_t row = 0; row <= part.along; ++row)
            for (std::uint32_t column = 0; column <= part.across; ++column) {
                const double u = part.u_from + wide * column, v = part.v_from + tall * row;
                const Place place = place_of(formed.form, part.face, about[column], down[row], u, v);
                const Vec3d out = rotated(formed.turn, scaled(place.out, back)), along = rotated(formed.turn, scaled(place.along, formed.size));
                const Vec3 side = mlibs::math::normalized(mlibs::math::narrowed(along * (1 / std::max(length(along), 1e-300))));
                mesh.positions.push_back(mlibs::math::narrowed(rotated(formed.turn, scaled(place.at, formed.size)) - pieces.middle));
                mesh.normals.push_back(mlibs::math::normalized(mlibs::math::narrowed(out * (1 / std::max(length(out), 1e-300)))));
                mesh.tangents.push_back({side.x, side.y, side.z, mirrored ? -1.0f : 1.0f});
                mesh.uvs.push_back({static_cast<float>(u), static_cast<float>(v)});
            }
        const std::uint32_t stride = part.across + 1;
        const auto triangle = [&](std::uint32_t one, std::uint32_t two, std::uint32_t three) {
            const Vec3 a = mesh.positions[one], b = mesh.positions[two], c = mesh.positions[three];
            if (a == b || b == c || c == a) return 0u;  // at a pole, or a cap's middle: no area
            for (const std::uint32_t index : mirrored ? std::array{one, three, two} : std::array{one, two, three}) mesh.indices.push_back(index);
            return 1u;
        };
        // A cap's first number goes round as it is seen from above: the lower one's is seen from below.
        const bool turned = formed.form == Form::cylinder && part.face == 2;
        // Clusters of 7 × 7 pieces: near each other, and few enough triangles.
        constexpr std::uint32_t block = 7;
        for (std::uint32_t top = 0; top < part.along; top += block)
            for (std::uint32_t left = 0; left < part.across; left += block) {
                std::uint32_t count = 0;
                for (std::uint32_t row = top; row < std::min(top + block, part.along); ++row)
                    for (std::uint32_t column = left; column < std::min(left + block, part.across); ++column) {
                        const std::uint32_t corner = first + row * stride + column;
                        const std::array<std::uint32_t, 4> four{corner, corner + stride, corner + stride + 1, corner + 1};
                        if (turned) count += triangle(four[0], four[3], four[1]) + triangle(four[3], four[2], four[1]);
                        else count += triangle(four[0], four[1], four[3]) + triangle(four[3], four[1], four[2]);
                    }
                if (count) runs.push_back(count);
            }
    }
    if (mesh.indices.empty()) return {};
    return clustered(std::move(mesh), runs).value_or(ClusteredMesh{});
}

}  // namespace mlibs::geom
