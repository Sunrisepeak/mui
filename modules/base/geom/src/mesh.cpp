module mlibs.geom.api;

import std;
import mlibs.message;
import mlibs.math;

namespace mlibs::geom {

namespace math = mlibs::math;

namespace {
bool number(float value) noexcept { return value == value && value - value == 0; }
bool numbers(Vec3 value) noexcept { return number(value.x) && number(value.y) && number(value.z); }
constexpr double turn = 6.283185307179586476925286766559;

void quad(Mesh& mesh, std::uint32_t first, std::uint32_t second, std::uint32_t third, std::uint32_t fourth) {
    for (const std::uint32_t index : {first, second, third, first, third, fourth}) mesh.indices.push_back(index);
}
}  // namespace

std::expected<void, std::string> append(Mesh& into, const Mesh& from, const Mat4& place) {
    if (from.positions.empty()) return {};
    const bool fresh = into.positions.empty();
    const auto same = [&](const auto& mine, const auto& theirs) { return fresh || mine.empty() == theirs.empty(); };
    if (!same(into.normals, from.normals) || !same(into.tangents, from.tangents) || !same(into.uvs, from.uvs) || !same(into.second_uvs, from.second_uvs) ||
        !same(into.colours, from.colours) || !same(into.joints, from.joints) || !same(into.weights, from.weights))
        return std::unexpected(std::string("the two meshes carry different kinds of corner data"));
    if (!fresh && into.targets.size() != from.targets.size())
        return std::unexpected(mlibs::message::format("{} morph targets and {} (the same number, or none)", into.targets.size(), from.targets.size()));
    for (std::size_t target = 0; !fresh && target < from.targets.size(); ++target)
        if (into.targets[target].positions.empty() != from.targets[target].positions.empty() || into.targets[target].normals.empty() != from.targets[target].normals.empty() ||
            into.targets[target].tangents.empty() != from.targets[target].tangents.empty())
            return std::unexpected(mlibs::message::format("morph target {} moves different kinds of corner data in the two meshes", target));
    const std::optional<Mat4> back = math::inverse(place);
    if (!back) return std::unexpected(std::string("a place that cannot be undone (no normals for it)"));
    const Mat4 normals = math::transposed(*back);
    const auto first = static_cast<std::uint32_t>(into.positions.size());
    for (const Vec3& at : from.positions) into.positions.push_back(math::point(place, at));
    for (const Vec3& normal : from.normals) into.normals.push_back(math::normalized(math::direction(normals, normal)));
    for (const Vec4& tangent : from.tangents) {
        const Vec3 turned = math::normalized(math::direction(place, Vec3{tangent.x, tangent.y, tangent.z}));
        into.tangents.push_back({turned.x, turned.y, turned.z, tangent.w});
    }
    into.uvs.insert(into.uvs.end(), from.uvs.begin(), from.uvs.end());
    into.second_uvs.insert(into.second_uvs.end(), from.second_uvs.begin(), from.second_uvs.end());
    into.colours.insert(into.colours.end(), from.colours.begin(), from.colours.end());
    into.joints.insert(into.joints.end(), from.joints.begin(), from.joints.end());
    into.weights.insert(into.weights.end(), from.weights.begin(), from.weights.end());
    // A target's moves turned as what they move (not of length 1: a move is a difference).
    if (fresh) into.targets.resize(from.targets.size());
    for (std::size_t target = 0; target < from.targets.size(); ++target) {
        const MorphTarget& moves = from.targets[target];
        MorphTarget& kept = into.targets[target];
        for (const Vec3& move : moves.positions) kept.positions.push_back(math::direction(place, move));
        for (const Vec3& move : moves.normals) kept.normals.push_back(math::direction(normals, move));
        for (const Vec3& move : moves.tangents) kept.tangents.push_back(math::direction(place, move));
    }
    for (const std::uint32_t index : from.indices) into.indices.push_back(first + index);
    return {};
}

std::expected<void, std::string> check(const Mesh& mesh) {
    const std::size_t count = mesh.positions.size();
    if (!mesh.normals.empty() && mesh.normals.size() != count) return std::unexpected(mlibs::message::format("{} normals for {} positions (one each, or none)", mesh.normals.size(), count));
    if (!mesh.tangents.empty() && mesh.tangents.size() != count) return std::unexpected(mlibs::message::format("{} tangents for {} positions (one each, or none)", mesh.tangents.size(), count));
    if (!mesh.uvs.empty() && mesh.uvs.size() != count) return std::unexpected(mlibs::message::format("{} uvs for {} positions (one each, or none)", mesh.uvs.size(), count));
    if (!mesh.second_uvs.empty() && mesh.second_uvs.size() != count) return std::unexpected(mlibs::message::format("{} second uvs for {} positions (one each, or none)", mesh.second_uvs.size(), count));
    if (!mesh.colours.empty() && mesh.colours.size() != count) return std::unexpected(mlibs::message::format("{} colours for {} positions (one each, or none)", mesh.colours.size(), count));
    if (mesh.joints.size() != mesh.weights.size()) return std::unexpected(mlibs::message::format("{} joints and {} weights (both, or neither)", mesh.joints.size(), mesh.weights.size()));
    if (!mesh.joints.empty() && mesh.joints.size() != count) return std::unexpected(mlibs::message::format("{} joints for {} positions (one each, or none)", mesh.joints.size(), count));
    if (mesh.indices.size() % 3) return std::unexpected(mlibs::message::format("{} indices: three a triangle", mesh.indices.size()));
    for (std::size_t index = 0; index < mesh.indices.size(); ++index)
        if (mesh.indices[index] >= count) return std::unexpected(mlibs::message::format("index {} names position {}, of {}", index, mesh.indices[index], count));
    for (std::size_t index = 0; index < count; ++index)
        if (!numbers(mesh.positions[index])) return std::unexpected(mlibs::message::format("position {} is not a number", index));
    for (std::size_t index = 0; index < mesh.normals.size(); ++index)
        if (!numbers(mesh.normals[index])) return std::unexpected(mlibs::message::format("normal {} is not a number", index));
    for (std::size_t target = 0; target < mesh.targets.size(); ++target) {
        const MorphTarget& moves = mesh.targets[target];
        for (const auto& [many, kind] : {std::pair{&moves.positions, "positions"}, std::pair{&moves.normals, "normals"}, std::pair{&moves.tangents, "tangents"}}) {
            if (!many->empty() && many->size() != count)
                return std::unexpected(mlibs::message::format("morph target {} moves {} {} of {} (one each, or none)", target, many->size(), kind, count));
            for (std::size_t index = 0; index < many->size(); ++index)
                if (!numbers((*many)[index])) return std::unexpected(mlibs::message::format("morph target {}'s move of {} {} is not a number", target, kind, index));
        }
    }
    return {};
}

Box3 bounds(const Mesh& mesh) noexcept { return Box3::of(mesh.positions); }

void compute_normals(Mesh& mesh) {
    mesh.normals.assign(mesh.positions.size(), Vec3{});
    for (std::size_t at = 0; at + 2 < mesh.indices.size(); at += 3) {
        const std::uint32_t first = mesh.indices[at], second = mesh.indices[at + 1], third = mesh.indices[at + 2];
        if (first >= mesh.positions.size() || second >= mesh.positions.size() || third >= mesh.positions.size()) continue;
        const Vec3 face = math::cross(mesh.positions[second] - mesh.positions[first], mesh.positions[third] - mesh.positions[first]);
        mesh.normals[first] = mesh.normals[first] + face, mesh.normals[second] = mesh.normals[second] + face, mesh.normals[third] = mesh.normals[third] + face;
    }
    for (Vec3& normal : mesh.normals) normal = math::normalized(normal);
}

std::expected<ClusteredMesh, std::string> clustered(Mesh mesh, std::uint32_t triangles) {
    if (!triangles) return std::unexpected(std::string("a cluster has a triangle at least"));
    const std::size_t total = mesh.triangles();
    std::vector<std::uint32_t> runs;
    for (std::size_t first = 0; first < total; first += triangles) runs.push_back(static_cast<std::uint32_t>(std::min<std::size_t>(triangles, total - first)));
    return clustered(std::move(mesh), runs);
}

std::expected<ClusteredMesh, std::string> clustered(Mesh mesh, std::span<const std::uint32_t> runs) {
    if (auto checked = check(mesh); !checked) return std::unexpected(checked.error());
    std::size_t said = 0;
    for (const std::uint32_t run : runs) {
        if (!run) return std::unexpected(std::string("a cluster has a triangle at least"));
        said += run;
    }
    if (said != mesh.triangles()) return std::unexpected(mlibs::message::format("the clusters hold {} triangles; the mesh has {}", said, mesh.triangles()));
    ClusteredMesh out;
    std::size_t first = 0;
    for (const std::uint32_t run : runs) {
        out.clusters.push_back({.first_index = static_cast<std::uint32_t>(first * 3), .triangle_count = run});
        first += run;
    }
    out.mesh = std::move(mesh);
    std::vector<Vec3> corners;
    refit(out, corners);
    return out;
}

std::vector<std::uint32_t> parts_of(const ClusteredMesh& mesh) {
    std::vector<std::uint32_t> out;
    for (const Cluster& cluster : mesh.clusters) out.push_back(cluster.part);
    std::ranges::sort(out);
    const auto same = std::ranges::unique(out);
    out.erase(same.begin(), same.end());
    return out;
}

namespace {

// A table of numbers by a key, open addressing, no more than half full: the same order of asking, the same table.
class Table {
public:
    static constexpr std::uint64_t none = ~std::uint64_t{0};
    explicit Table(std::size_t most) : keys_(std::bit_ceil(most * 2 + 2), none), values_(keys_.size()) {}
    // Where the key is or would be.
    [[nodiscard]] std::size_t slot(std::uint64_t key) const noexcept {
        std::size_t at = static_cast<std::size_t>((key * 0x9E3779B97F4A7C15u) >> 20) & (keys_.size() - 1);
        while (keys_[at] != none && keys_[at] != key) at = (at + 1) & (keys_.size() - 1);
        return at;
    }
    std::vector<std::uint64_t> keys_;
    std::vector<std::uint32_t> values_;
};

}  // namespace

std::vector<std::uint32_t> places_of(const Mesh& mesh) {
    std::vector<std::uint32_t> out(mesh.positions.size());
    // The first corner of each kind of place, those of one key one after another.
    std::vector<std::uint32_t> next(mesh.positions.size(), 0xffffffffu);
    Table first(mesh.positions.size());
    for (std::uint32_t corner = 0; corner < out.size(); ++corner) {
        const Vec3 at = mesh.positions[corner];
        const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value + 0.0f); };  // −0 as 0
        std::uint64_t key = (static_cast<std::uint64_t>(bits(at.x)) * 0x9E3779B97F4A7C15u) ^ (static_cast<std::uint64_t>(bits(at.y)) * 0xC2B2AE3D27D4EB4Fu) ^ (static_cast<std::uint64_t>(bits(at.z)) << 21);
        if (key == Table::none) --key;
        const std::size_t slot = first.slot(key);
        out[corner] = corner;
        if (first.keys_[slot] == Table::none) {
            first.keys_[slot] = key, first.values_[slot] = corner;
            continue;
        }
        std::uint32_t other = first.values_[slot];
        while (!(mesh.positions[other] == at) && next[other] != 0xffffffffu) other = next[other];
        if (mesh.positions[other] == at) out[corner] = other;
        else next[other] = corner;
    }
    return out;
}

std::vector<std::vector<std::uint32_t>> rims_of(const Mesh& mesh, std::span<const std::uint32_t> places, std::span<const std::uint8_t> chosen) {
    // Each side as it goes round its triangle; met the other way by a neighbour, neither is on the rim.
    const auto count = static_cast<std::size_t>(std::ranges::count_if(chosen, [](std::uint8_t one) { return one != 0; }));
    Table open(count * 3);
    std::vector<std::uint8_t> live(open.keys_.size());
    for (std::uint32_t triangle = 0; triangle < mesh.triangles() && triangle < chosen.size(); ++triangle) {
        if (!chosen[triangle]) continue;
        const std::array<std::uint32_t, 3> at{places[mesh.indices[triangle * 3]], places[mesh.indices[triangle * 3 + 1]], places[mesh.indices[triangle * 3 + 2]]};
        if (at[0] == at[1] || at[1] == at[2] || at[2] == at[0]) continue;
        for (std::size_t side = 0; side < 3; ++side) {
            const std::uint64_t from = at[side], to = at[(side + 1) % 3];
            const std::size_t back = open.slot(to << 32 | from);
            if (open.keys_[back] != Table::none && live[back]) {
                live[back] = 0;
                continue;
            }
            const std::size_t slot = open.slot(from << 32 | to);
            open.keys_[slot] = from << 32 | to, live[slot] = 1;
        }
    }
    // What is left, by where each begins; then end to end from the lowest corner on.
    std::vector<std::array<std::uint32_t, 2>> sides;
    for (std::size_t slot = 0; slot < open.keys_.size(); ++slot)
        if (live[slot]) sides.push_back({static_cast<std::uint32_t>(open.keys_[slot] >> 32), static_cast<std::uint32_t>(open.keys_[slot])});
    std::ranges::sort(sides);
    std::vector<std::uint8_t> used(sides.size());
    std::vector<std::vector<std::uint32_t>> out;
    for (std::size_t first = 0; first < sides.size(); ++first) {
        if (used[first]) continue;
        std::vector<std::uint32_t>& rim = out.emplace_back();
        for (std::size_t side = first; side < sides.size() && !used[side];) {
            used[side] = 1;
            rim.push_back(sides[side][0]);
            const std::uint32_t to = sides[side][1];
            if (to == rim.front()) break;
            auto on = std::ranges::lower_bound(sides, to, {}, [](const auto& one) { return one[0]; });
            while (on != sides.end() && (*on)[0] == to && used[static_cast<std::size_t>(on - sides.begin())]) ++on;
            if (on == sides.end() || (*on)[0] != to) {
                rim.push_back(to);
                break;
            }
            side = static_cast<std::size_t>(on - sides.begin());
        }
    }
    return out;
}

void refit(ClusteredMesh& mesh, std::vector<Vec3>& normals) {
    for (Cluster& cluster : mesh.clusters) {
        const std::span<const std::uint32_t> indices(mesh.mesh.indices.data() + cluster.first_index, static_cast<std::size_t>(cluster.triangle_count) * 3);
        const std::vector<Vec3>& positions = mesh.mesh.positions;
        normals.resize(cluster.triangle_count);
        Vec3 facing{};
        Box3 box;
        for (std::size_t triangle = 0; triangle < normals.size(); ++triangle) {
            const Vec3 one = positions[indices[triangle * 3]], two = positions[indices[triangle * 3 + 1]], three = positions[indices[triangle * 3 + 2]];
            box.grow(one), box.grow(two), box.grow(three);
            normals[triangle] = math::normalized(math::cross(two - one, three - one));
            facing = facing + normals[triangle];
        }
        const Vec3 centre = box.empty() ? Vec3{} : box.centre();
        float farthest = 0;
        for (const std::uint32_t index : indices) farthest = std::max(farthest, math::dot(positions[index] - centre, positions[index] - centre));
        cluster.bounds = {centre, std::sqrt(farthest)};
        // The cone: about the mean of the triangles' normals, as wide as the one farthest from it; said only where
        // they all face within a quarter turn of that mean (else there is nowhere the whole cluster faces away from).
        const Vec3 axis = math::normalized(facing);
        float least = 1;
        for (const Vec3 normal : normals)
            if (!(normal == Vec3{})) least = std::min(least, math::dot(axis, normal));  // a triangle of no area faces nowhere
        cluster.cone_axis = {0, 0, 1}, cluster.cone_cutoff = 2;
        if (!(axis == Vec3{}) && least > 0.1f) {
            cluster.cone_axis = axis;
            cluster.cone_cutoff = std::sqrt(1 - least * least);
        }
    }
}

Mesh box(Vec3 half) {
    Mesh mesh;
    // A face: its normal, and the two directions across it (right, up) with cross(right, up) = normal.
    struct Face { Vec3 normal, right, up; };
    const std::array<Face, 6> faces{{{{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},
                                     {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}}};
    for (const Face& face : faces) {
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        const std::array<std::pair<float, float>, 4> corners{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
        for (const auto& [across, along] : corners) {
            mesh.positions.push_back(math::scaled(face.normal + face.right * across + face.up * along, half));
            mesh.normals.push_back(face.normal);
            mesh.tangents.push_back({face.right, 1.0f});
            mesh.uvs.push_back({(across + 1) * 0.5f, (1 - along) * 0.5f});
        }
        quad(mesh, first, first + 1, first + 2, first + 3);
    }
    return mesh;
}

Mesh sheet(float width, float depth, std::uint32_t across, std::uint32_t along) {
    Mesh mesh;
    across = std::max(across, 1u), along = std::max(along, 1u);
    for (std::uint32_t row = 0; row <= along; ++row)
        for (std::uint32_t column = 0; column <= across; ++column) {
            const float u = static_cast<float>(column) / static_cast<float>(across), v = static_cast<float>(row) / static_cast<float>(along);
            mesh.positions.push_back({(u - 0.5f) * width, 0, (v - 0.5f) * depth});
            mesh.normals.push_back({0, 1, 0});
            mesh.tangents.push_back({1, 0, 0, 1});
            mesh.uvs.push_back({u, v});
        }
    const std::uint32_t stride = across + 1;
    for (std::uint32_t row = 0; row < along; ++row)
        for (std::uint32_t column = 0; column < across; ++column) {
            const std::uint32_t corner = row * stride + column;
            quad(mesh, corner, corner + stride, corner + stride + 1, corner + 1);
        }
    return mesh;
}

Mesh sphere(float radius, std::uint32_t rings, std::uint32_t sectors) {
    Mesh mesh;
    rings = std::max(rings, 2u), sectors = std::max(sectors, 3u);
    for (std::uint32_t ring = 0; ring <= rings; ++ring) {
        const double down = turn * 0.5 * ring / rings;  // from the north pole
        // The poles exactly, and the seam's two columns at the same place bit for bit: the shape is closed.
        const float level = ring == 0 ? 1.0f : ring == rings ? -1.0f : static_cast<float>(math::det::cos(down));
        const float reach = ring == 0 || ring == rings ? 0.0f : static_cast<float>(math::det::sin(down));
        for (std::uint32_t sector = 0; sector <= sectors; ++sector) {
            const double around = turn * (sector % sectors) / sectors;
            const auto cosine = static_cast<float>(math::det::cos(around)), sine = static_cast<float>(math::det::sin(around));
            const Vec3 out{reach * cosine, level, -reach * sine};
            mesh.positions.push_back(out * radius);
            mesh.normals.push_back(out);
            mesh.tangents.push_back({-sine, 0, -cosine, 1});
            mesh.uvs.push_back({static_cast<float>(sector) / static_cast<float>(sectors), static_cast<float>(ring) / static_cast<float>(rings)});
        }
    }
    const std::uint32_t stride = sectors + 1;
    for (std::uint32_t ring = 0; ring < rings; ++ring)
        for (std::uint32_t sector = 0; sector < sectors; ++sector) {
            const std::uint32_t corner = ring * stride + sector;
            // At a pole one of a band's two triangles has no area: left out.
            if (ring != 0) for (const std::uint32_t index : {corner, corner + stride, corner + 1}) mesh.indices.push_back(index);
            if (ring + 1 != rings) for (const std::uint32_t index : {corner + 1, corner + stride, corner + stride + 1}) mesh.indices.push_back(index);
        }
    return mesh;
}

Mesh cylinder(float radius, float height, std::uint32_t sectors) {
    Mesh mesh;
    sectors = std::max(sectors, 3u);
    const float top = height * 0.5f;
    // The side: a seam's two columns share positions and differ in u.
    for (std::uint32_t sector = 0; sector <= sectors; ++sector) {
        const double around = turn * (sector % sectors) / sectors;
        const auto cosine = static_cast<float>(math::det::cos(around)), sine = static_cast<float>(math::det::sin(around));
        for (const float level : {top, -top}) {
            mesh.positions.push_back({radius * cosine, level, -radius * sine});
            mesh.normals.push_back({cosine, 0, -sine});
            mesh.tangents.push_back({-sine, 0, -cosine, 1});
            mesh.uvs.push_back({static_cast<float>(sector) / static_cast<float>(sectors), level > 0 ? 0.0f : 1.0f});
        }
    }
    for (std::uint32_t sector = 0; sector < sectors; ++sector) {
        const std::uint32_t corner = sector * 2;
        quad(mesh, corner, corner + 1, corner + 3, corner + 2);
    }
    // The caps: a fan about a middle each.
    for (const float side : {1.0f, -1.0f}) {
        const auto middle = static_cast<std::uint32_t>(mesh.positions.size());
        mesh.positions.push_back({0, top * side, 0}), mesh.normals.push_back({0, side, 0}), mesh.tangents.push_back({1, 0, 0, 1}), mesh.uvs.push_back({0.5f, 0.5f});
        for (std::uint32_t sector = 0; sector <= sectors; ++sector) {
            const double around = turn * (sector % sectors) / sectors;
            const auto cosine = static_cast<float>(math::det::cos(around)), sine = static_cast<float>(math::det::sin(around));
            mesh.positions.push_back({radius * cosine, top * side, -radius * sine});
            mesh.normals.push_back({0, side, 0});
            mesh.tangents.push_back({1, 0, 0, 1});
            mesh.uvs.push_back({0.5f + 0.5f * cosine, 0.5f + 0.5f * sine * side});
        }
        for (std::uint32_t sector = 0; sector < sectors; ++sector) {
            const std::uint32_t one = middle + 1 + sector, next = one + 1;
            if (side > 0) for (const std::uint32_t index : {middle, one, next}) mesh.indices.push_back(index);
            else for (const std::uint32_t index : {middle, next, one}) mesh.indices.push_back(index);
        }
    }
    return mesh;
}

Mesh surface(const std::function<float(float x, float z)>& height, Vec2 x_range, Vec2 z_range, std::uint32_t across, std::uint32_t along) {
    Mesh mesh;
    across = std::max(across, 1u), along = std::max(along, 1u);
    // The top, then the same corners again for the underside (their normals the other way).
    for (int side = 0; side < 2; ++side)
        for (std::uint32_t row = 0; row <= along; ++row)
            for (std::uint32_t column = 0; column <= across; ++column) {
                const float u = static_cast<float>(column) / static_cast<float>(across), v = static_cast<float>(row) / static_cast<float>(along);
                const float x = x_range.x + (x_range.y - x_range.x) * u, z = z_range.x + (z_range.y - z_range.x) * v;
                const float y = height(x, z);
                mesh.positions.push_back({x, std::isfinite(y) ? y : 0.0f, z});
                mesh.uvs.push_back({u, v});
            }
    const std::uint32_t stride = across + 1, under = stride * (along + 1);
    for (std::uint32_t row = 0; row < along; ++row)
        for (std::uint32_t column = 0; column < across; ++column) {
            const std::uint32_t corner = row * stride + column;
            quad(mesh, corner, corner + stride, corner + stride + 1, corner + 1);
            quad(mesh, under + corner, under + corner + 1, under + corner + stride + 1, under + corner + stride);
        }
    compute_normals(mesh);
    return mesh;
}

double volume(const Mesh& mesh) noexcept {
    double six = 0;
    for (std::size_t at = 0; at + 2 < mesh.indices.size(); at += 3) {
        const Vec3 a = mesh.positions[mesh.indices[at]], b = mesh.positions[mesh.indices[at + 1]], c = mesh.positions[mesh.indices[at + 2]];
        six += static_cast<double>(a.x) * (static_cast<double>(b.y) * c.z - static_cast<double>(b.z) * c.y) + static_cast<double>(a.y) * (static_cast<double>(b.z) * c.x - static_cast<double>(b.x) * c.z) +
               static_cast<double>(a.z) * (static_cast<double>(b.x) * c.y - static_cast<double>(b.y) * c.x);
    }
    return six / 6;
}

}  // namespace mlibs::geom
