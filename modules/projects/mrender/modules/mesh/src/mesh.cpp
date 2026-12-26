module mrender.mesh;

import std;
import :target;

namespace mrender::mesh {

namespace {

using mlibs::math::Vec4;
namespace math = mlibs::math;
namespace geom = mlibs::geom;

// A triangle's corner as the pass carries it: where it is in clip space now and was the frame before, its
// normal and its place in the world.
struct Corner {
    Vec4 clip, before;
    Vec3 normal, place;
    Vec4 uv{0, 0, 0, 0};       // the mesh's place in its pictures: its first texture coordinates, and its second
    Vec4 tangent{0, 0, 0, 0};  // in the world; all 0: the mesh has none
    Vec4 colour{1, 1, 1, 1};   // the mesh's own at the corner (`Mesh::colours`), or white
};
Vec4 mixed(const Vec4& from, const Vec4& to, float share) noexcept {
    return {from.x + (to.x - from.x) * share, from.y + (to.y - from.y) * share, from.z + (to.z - from.z) * share, from.w + (to.w - from.w) * share};
}
// Of a corner's (or a difference's) two sets of texture coordinates, the one `set` names.
Vec2 set_of(const Vec4& uv, std::uint8_t set) noexcept { return set ? Vec2{uv.z, uv.w} : Vec2{uv.x, uv.y}; }
Corner mixed(const Corner& from, const Corner& to, float share) noexcept {
    return {mixed(from.clip, to.clip, share), mixed(from.before, to.before, share), math::mix(from.normal, to.normal, share), math::mix(from.place, to.place, share),
            mixed(from.uv, to.uv, share),
            {from.tangent.x + (to.tangent.x - from.tangent.x) * share, from.tangent.y + (to.tangent.y - from.tangent.y) * share, from.tangent.z + (to.tangent.z - from.tangent.z) * share,
             from.tangent.w},
            mixed(from.colour, to.colour, share)};
}
// The view's volume and a guard band about it: the depth's two planes, and eight widths to each side — past
// which a corner's place on the screen would be too large a number to snap exactly.
constexpr float guard = 8;
constexpr int planes = 6;
float inside(const Vec4& clip, int plane) noexcept {
    switch (plane) {
        case 0: return clip.z;
        case 1: return clip.w - clip.z;
        case 2: return clip.x + guard * clip.w;
        case 3: return guard * clip.w - clip.x;
        case 4: return clip.y + guard * clip.w;
        default: return guard * clip.w - clip.y;
    }
}
// The view's own sides, for leaving out what is wholly beyond one of them.
float within(const Vec4& clip, int side) noexcept {
    switch (side) {
        case 0: return clip.z;
        case 1: return clip.w - clip.z;
        case 2: return clip.x + clip.w;
        case 3: return clip.w - clip.x;
        case 4: return clip.y + clip.w;
        default: return clip.w - clip.y;
    }
}
using Polygon = std::array<Corner, 12>;
// What of the polygon is inside every plane (Sutherland and Hodgman): its corners in the same order round.
int clipped(Polygon& polygon, int count) noexcept {
    Polygon other;
    for (int plane = 0; plane < planes && count >= 3; ++plane) {
        int kept = 0;
        for (int index = 0; index < count; ++index) {
            const Corner &here = polygon[index], &next = polygon[(index + 1) % count];
            const float at_here = inside(here.clip, plane), at_next = inside(next.clip, plane);
            if (at_here >= 0) other[kept++] = here;
            if ((at_here >= 0) != (at_next >= 0)) other[kept++] = mixed(here, next, at_here / (at_here - at_next));
        }
        polygon = other, count = kept;
    }
    return count;
}

// Linear light to an sRGB byte, by a table of mlibs.math's display curve.
std::uint8_t encoded(float linear) noexcept {
    static const std::array<std::uint8_t, 4096> table = [] {
        std::array<std::uint8_t, 4096> made{};
        for (std::size_t index = 0; index < made.size(); ++index) made[index] = math::color::byte_of_linear(static_cast<double>(index) / 4095.0);
        return made;
    }();
    const float held = linear >= 0 ? (linear <= 1 ? linear : 1) : 0;  // not a number: 0
    return table[static_cast<std::size_t>(held * 4095.0f + 0.5f)];
}

// Linear light to sRGB, 0 to 255, by a table over the light's root — fine where the curve is steep.
float shown_as(float linear) noexcept {
    static const std::array<float, 4097> table = [] {
        std::array<float, 4097> made{};
        for (std::size_t index = 0; index < made.size(); ++index) {
            const double root = static_cast<double>(index) / 4096.0;
            made[index] = static_cast<float>(255 * math::color::display_of_linear(root * root));
        }
        return made;
    }();
    const float place = std::sqrt(linear >= 0 ? (linear <= 1 ? linear : 1) : 0) * 4096.0f;
    const auto  index = std::min(static_cast<std::size_t>(place), std::size_t{4095});
    return table[index] + (table[index + 1] - table[index]) * (place - static_cast<float>(index));
}
// Interleaved gradient noise (Jimenez, 2014): 0 to 1, as unlike its neighbours as it can be, the same at a pixel in every frame.
float unevenly(int x, int y) noexcept {
    const float along = 0.06711056f * static_cast<float>(x) + 0.00583715f * static_cast<float>(y), part = 52.9829189f * (along - std::floor(along));
    return part - std::floor(part);
}

// A light as the pixels use it.
struct Lamp {
    scene::LightKind kind = scene::LightKind::sun;
    Vec3  colour;        // times its intensity
    Vec3  at, toward;    // toward: of length 1
    float range = 1, cone_cosine = 0;
    bool  physical = false;
    float inner_cosine = 2;
    bool  highlight = true;  // `scene::Light::highlight`
    float radius = 0;        // `scene::Light::radius`
    Vec3  radiance{0, 0, 0};  // `scene::Light::radiance`
    Vec2  draw{0, 0};        // a lamp with a size: what its points are turned by this moment
    // What of its light comes `apart` away along `along` (of length 1, from the place toward the lamp): `near` is
    // windowed's 1 − (apart / range)², the passes taking its square as before.
    [[nodiscard]] float physical_share(float apart, Vec3 along) const noexcept {
        const float edge = kind == scene::LightKind::spot ? soft_edge(cone_cosine, inner_cosine, -math::dot(along, toward)) : 1.0f;
        return physical_reach(range, apart) * edge;
    }
};
constexpr std::size_t most_lamps = 32;

// Whether a ray meets anything of a mesh no further than `farthest`, the surface being `material`'s (as `meet`).
[[nodiscard]] bool blocks(const geom::Ray& ray, const geom::Mesh& mesh, const geom::Bvh& tree, const Material* material, const Texture* picture, float farthest) noexcept;

// A smooth surface drawn as flat faces: how far off its face a ray from `place` on it starts, so that it leaves the
// surface the corners' normals describe and does not meet the faces beside its own (Hanika, "Hacking the shadow
// terminator", 2021). The place is put on each corner's tangent plane where it is under it, and the three are mixed
// as the corners are. Nothing where the corners face one way, or one of them faces the other side of the face.
struct Rounding {
    std::array<Vec3, 3> at{}, normal{};  // the corners, and their normals of length 1
    bool                round = false;

    // `facing` is -1 where the surface is seen from behind and its normals turned about.
    [[nodiscard]] Vec3 off(Vec3 place, const std::array<float, 3>& part, float facing) const noexcept {
        Vec3 out{0, 0, 0};
        if (!round) return out;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const Vec3 way = normal[corner] * facing;
            out = out - way * (std::min(math::dot(place - at[corner], way), 0.0f) * part[corner]);
        }
        return out;
    }
};

Rounding rounding_of(const std::array<Vec3, 3>& at, const std::array<Vec3, 3>& normal) noexcept {
    Rounding out{at, normal, false};
    if (normal[0] == normal[1] && normal[1] == normal[2]) return out;
    const Vec3 face = math::cross(at[1] - at[0], at[2] - at[0]);
    int before = 0;
    for (std::size_t corner = 0; corner < 3; ++corner) {
        const float length = math::length(normal[corner]);
        if (!(length > 0)) return out;
        out.normal[corner] = normal[corner] * (1.0f / length);
        const float side = math::dot(out.normal[corner], face);
        before += side > 0 ? 1 : side < 0 ? -1 : 0;
    }
    out.round = before == 3 || before == -3;
    return out;
}

// Whether what is behind the scene is the surroundings' picture, and else the background's light at a pixel: one
// colour, or from the middle's to the edges' (`Options::edges`).
bool pictured_behind(const Options& options) noexcept { return options.environment.on && options.environment.picture && options.environment.behind; }
Vec3 backdrop(const Options& options, int column, int row, int width, int height) noexcept {
    if (!options.edges) return options.background;
    const float across = 2 * (static_cast<float>(column) + 0.5f) / static_cast<float>(width) - 1, down = 2 * (static_cast<float>(row) + 0.5f) / static_cast<float>(height) - 1;
    const float far = std::min(1.0f, (across * across + down * down) / 1.5f);
    return options.background + (*options.edges - options.background) * (far * (2 - far));
}

struct Raster {
    Targets&       out;
    const Options& options;
    Stats*         stats;
    std::span<const Lamp> lamps;
    std::span<const Caster> casters;
    Material       material;
    Pixel          id;
    bool           still = true;  // the draw is where it was, seen from where it was seen: its pixels moved by 0, exactly
    Mat4           aside;         // this frame's jitter, in clip space
    Vec3           eye{};         // the view's, in the world
    bool           fog = false;
    std::uint64_t  at_pixel = 0;       // the pixel being shaded: what its own rays are drawn from
    Vec3           base{};             // the draw's own base colour: what a texture's light multiplies
    const Texture* texture = nullptr;  // the draw's, or none
    // The draw's other pictures, or none, and what of the material they multiply.
    const Texture* surface = nullptr;
    const Texture* normal_picture = nullptr;
    const Texture* glow = nullptr;
    const Texture* shade = nullptr;
    const Texture* clearness = nullptr;  // how much goes through (red), and how thick it is (green)
    const Texture* thick = nullptr;
    Material       own;         // the draw's material as it says, before any picture
    std::vector<Laid>* laid = nullptr;  // the draw is seen through: its samples are kept here, to be laid over the frame
    Looks*         looks = nullptr;     // each pixel looked at in four places: what each of them has, or none
    std::vector<Looks::Apart>* set_apart = nullptr;  // of the band filled, where a pixel's places differ
    float          shaded = 1;  // the share of the light from everywhere the shade picture lets through here
    bool           turned_over = false;  // the instance's place mirrors it: its triangles go round the other way as seen
    bool           coloured = false;     // the mesh has a colour at each corner
    // The clear coat's pictures (`Material::coat`, `coat_rough`, `coat_normal`), or none, and the coat's normal at
    // the pixel being shaded: the surface's own before its normal picture, or the coat's own picture's.
    const Texture* coat = nullptr;
    const Texture* coat_rough = nullptr;
    const Texture* coat_normal_picture = nullptr;
    const Texture* sheen_picture = nullptr;
    const Texture* anisotropy_picture = nullptr;
    const Texture* film = nullptr;        // how much film (red), how thick (green)
    const Texture* film_thick = nullptr;
    Vec3           drawn_out{0, 0, 0};  // the way the highlight is drawn out along at this pixel, or none
    Vec3           rounded{0, 0, 0};    // off the face to the smooth surface, at the place being lit (`Rounding`)
    Vec3           coat_normal{0, 0, 1};
    // What lets light through shows the light of what is whole behind it (`Material::transmission`): that light
    // at every size, the view's clip space (unjittered) and the instance's place and its inverse.
    const Texture* behind = nullptr;
    Mat4           clip, world, back;
    // The draw's own mesh and its tree, or none: a solid that lets light through is gone through along them — the
    // ray bent in, met again where it leaves (bent back in at each face it cannot leave by), bent out — and where it
    // goes then is traced through `whole` (D-184: the ray query is geometry's).
    const geom::Mesh* inside = nullptr;
    const geom::Bvh*  inside_tree = nullptr;
    std::span<const Caster> whole;

    // Where a ray in the draw's own mesh (`from`, `along` of length 1, its own space) meets it next, beyond `beyond`:
    // how far, and the mesh's normal there (its corners' between them, or the face's), in its own space.
    struct Inside {
        float distance;
        Vec3  normal;
    };
    [[nodiscard]] std::optional<Inside> inside_meet(Vec3 from, Vec3 along, float beyond) const noexcept {
        const geom::Mesh& mesh = *inside;
        const geom::Ray ray{from, along};
        const auto corners_of = [&](std::uint32_t triangle) -> std::optional<std::array<std::uint32_t, 3>> {
            const std::size_t at = static_cast<std::size_t>(triangle) * 3;
            if (at + 2 >= mesh.indices.size()) return std::nullopt;
            const std::array<std::uint32_t, 3> corner{mesh.indices[at], mesh.indices[at + 1], mesh.indices[at + 2]};
            if (corner[0] >= mesh.positions.size() || corner[1] >= mesh.positions.size() || corner[2] >= mesh.positions.size()) return std::nullopt;
            return corner;
        };
        const std::optional<geom::RayHit> hit = geom::nearest(*inside_tree, ray, [&](std::uint32_t triangle) -> std::optional<float> {
            const auto corner = corners_of(triangle);
            if (!corner) return std::nullopt;
            const std::optional<float> distance = geom::meet(ray, mesh.positions[(*corner)[0]], mesh.positions[(*corner)[1]], mesh.positions[(*corner)[2]]);
            return distance && *distance > beyond ? distance : std::nullopt;
        });
        if (!hit) return std::nullopt;
        const std::array<std::uint32_t, 3> corner = *corners_of(hit->item);
        const Vec3 first = mesh.positions[corner[0]], one = mesh.positions[corner[1]] - first, other = mesh.positions[corner[2]] - first;
        Vec3 normal = math::cross(one, other);
        if (mesh.normals.size() == mesh.positions.size()) {
            // Where on the triangle: the corners' shares, from the place met.
            const Vec3 to = from + along * hit->distance - first;
            const float oo = math::dot(one, one), ot = math::dot(one, other), tt = math::dot(other, other);
            const float po = math::dot(to, one), pt = math::dot(to, other), whole_area = oo * tt - ot * ot;
            if (whole_area > 0) {
                const float second = (tt * po - ot * pt) / whole_area, third = (oo * pt - ot * po) / whole_area;
                const Vec3 smooth = mesh.normals[corner[0]] * (1.0f - second - third) + mesh.normals[corner[1]] * second + mesh.normals[corner[2]] * third;
                if (math::dot(smooth, smooth) > 0) normal = smooth;
            }
        }
        return Inside{hit->distance, normal};
    }

    // Where a ray in the world (`along` not made of length 1 again in each mesh) first meets what is whole: how far
    // in lengths of `along`, or none.
    [[nodiscard]] std::optional<float> whole_meet(Vec3 from, Vec3 along) const noexcept {
        const geom::Ray ray{from, along};
        std::optional<float> nearest;
        for (const Caster& thing : whole) {
            const std::optional<float> box = geom::meet(ray, thing.bounds);
            if (!box || (nearest && *box > *nearest)) continue;
            const geom::Ray within{math::point(thing.back, from), math::direction(thing.back, along)};
            if (const std::optional<geom::RayHit> hit = meet(within, *thing.mesh, *thing.tree, thing.material, thing.picture, nearest.value_or(std::numeric_limits<float>::max())))
                if (!nearest || hit->distance < *nearest) nearest = hit->distance;
        }
        return nearest;
    }

    // The way through a solid: from `place` (in the world) bent in along `way` (of length 1), to where it leaves
    // and the way it goes on. Light that meets a face at more than the critical angle is mirrored back in (at most
    // `bounces` times); a ray that finds no way out, or a mesh not closed where it was entered, gives none.
    struct Way {
        Vec3  leaves, onward;
        float length;  // in the world, inside
    };
    [[nodiscard]] std::optional<Way> gone_through(Vec3 place, Vec3 way) const noexcept {
        constexpr int bounces = 4;
        const float ior = std::max(material.ior, 1e-3f);
        Vec3 at = place, along = way;
        float length = 0;
        for (int bounce = 0; bounce <= bounces; ++bounce) {
            const Vec3 own_from = math::point(back, at), own_way = math::normalized(math::direction(back, along));
            // Not the face it was entered or mirrored at: a thousandth of the mesh's own size on.
            const Vec3 size = inside_tree->nodes.empty() ? Vec3{1, 1, 1} : inside_tree->nodes[0].bounds.high - inside_tree->nodes[0].bounds.low;
            const float beyond = 1e-4f * std::max({size.x, size.y, size.z});
            const std::optional<Inside> met = inside_meet(own_from, own_way, beyond);
            if (!met) return std::nullopt;
            const Vec3 next = math::point(world, own_from + own_way * met->distance);
            length += math::length(next - at);
            Vec3 out = math::normalized(math::direction(math::transposed(back), met->normal));
            float leaving = math::dot(out, along);
            if (leaving < 0) out = out * -1.0f, leaving = -leaving;  // the face's own way out, whichever way it was wound
            const float under = 1.0f - ior * ior * (1.0f - leaving * leaving);
            at = next;
            if (under < 0) {
                along = math::normalized(along - out * (2.0f * leaving));  // mirrored back in
                continue;
            }
            return Way{next, math::normalized(along * ior - out * (ior * leaving - std::sqrt(under))), length};
        }
        return std::nullopt;
    }

    // The light that comes through the surface at `place` (facing the eye along `normal`) from what is behind
    // it: where the eye's ray, bent into the surface (by `ior`) and gone its thickness, leaves it — straight
    // behind for a thin wall — read from the light of what is whole there, blurred as rough as the surface is,
    // through its colour and what its inside takes of the way gone. `own`: the pixel's place in the frame. Where
    // nothing is drawn behind, the background shows through: `clear`, how much of the pixel it is.
    struct ComeThrough {
        Vec3  light;
        float clear = 0;
    };
    [[nodiscard]] ComeThrough transmitted(Vec3 normal, Vec3 place, Vec2 own) const noexcept {
        const float share = std::clamp(material.transmission, 0.0f, 1.0f) * (1.0f - std::clamp(material.metallic, 0.0f, 1.0f));
        if (!behind || behind->sizes.empty() || !(share > 0)) return {};
        Vec3 leaves = place, through{1, 1, 1};
        std::optional<Vec2> there;
        if (material.thickness > 0) {
            const Vec3 in = math::normalized(place - eye);
            const float bends = 1.0f / std::max(material.ior, 1e-3f), facing = -math::dot(normal, in);
            const float under = 1.0f - bends * bends * (1.0f - facing * facing);
            const Vec3 way = under < 0 ? in : math::normalized(in * bends + normal * (bends * facing - std::sqrt(under)));
            float length = 0;
            // With the mesh's tree, the true way: through the solid and out, and on to what it meets there (or the
            // surroundings, infinitely far along it). Without, the thickness the material gives, straight on.
            const std::optional<Way> gone = inside && inside_tree ? gone_through(place, way) : std::nullopt;
            if (gone) {
                length = gone->length, leaves = gone->leaves;
                const std::optional<float> far = whole_meet(gone->leaves, gone->onward);
                const Vec4 seen = far ? clip * Vec4{gone->leaves + gone->onward * *far, 1.0f} : clip * Vec4{gone->onward, 0.0f};
                if (seen.w > 0) there = Vec2{seen.x / seen.w * 0.5f + 0.5f, 0.5f - seen.y / seen.w * 0.5f};
            } else {
                // The thickness is the mesh's own: the way taken into the mesh, so long there, and back to the world.
                const Vec3 own_way = math::normalized(math::direction(back, way));
                const Vec3 straight = math::direction(world, own_way * material.thickness);
                leaves = place + straight;
                length = math::length(straight);
            }
            if (material.attenuation_distance > 0 && material.attenuation_distance < std::numeric_limits<float>::infinity() && length > 0) {
                const double times = static_cast<double>(length) / static_cast<double>(material.attenuation_distance);
                const auto of = [&](float colour) { return colour >= 1 ? 1.0f : colour <= 0 ? 0.0f : static_cast<float>(math::det::pow(static_cast<double>(colour), times)); };
                through = {of(material.attenuation.x), of(material.attenuation.y), of(material.attenuation.z)};
            }
        }
        if (!there) {
            const Vec4 at = clip * Vec4{leaves, 1.0f};
            there = at.w > 0 ? Vec2{at.x / at.w * 0.5f + 0.5f, 0.5f - at.y / at.w * 0.5f} : own;
        }
        // As rough as the surface, the more so the more it bends (none at an index of 1, all at 1.5 and up): its
        // footprint the frame's side to that power (three.js's measure, as a texel count).
        const float rough = std::clamp(material.roughness, 0.0f, 1.0f) * std::clamp(material.ior * 2.0f - 2.0f, 0.0f, 1.0f);
        const float footprint = static_cast<float>(math::det::pow(static_cast<double>(std::max(behind->width, behind->height)), static_cast<double>(rough)));
        const Texture::Seen seen = behind->seen_at(*there, footprint);
        const Vec3 tint = math::scaled(material.base, through);
        return {math::scaled(tint, seen.light) * (share * seen.cover), share * (1.0f - seen.cover) * (tint.x + tint.y + tint.z) / 3.0f};
    }

    // Where a ray from `place` on the surface starts: off the face onto the smooth surface it is drawn for, and a
    // little off that, or it meets the surface it left.
    [[nodiscard]] Vec3 leaving(Vec3 place, Vec3 normal) const noexcept { return place + rounded + normal * ray_lift; }

    // Whether anything is between `from` and a light `reach` away along `toward` (of length 1). The ray is taken
    // into each mesh's own space as it is — not made of length 1 again — so a distance along it is the world's.
    bool hidden_from(Vec3 from, Vec3 toward, float reach) noexcept {
        ++stats->rays;
        const geom::Ray ray{from, toward};
        for (const Caster& caster : casters) {
            const std::optional<float> box = geom::meet(ray, caster.bounds);
            if (!box || *box > reach) continue;
            const geom::Ray within{math::point(caster.back, from), math::direction(caster.back, toward)};
            if (blocks(within, *caster.mesh, *caster.tree, caster.material, caster.picture, reach)) {
                ++stats->shadowed;
                return true;
            }
        }
        return false;
    }

    // The share of the light from everywhere that reaches `place`: of rays about the normal (likelier the nearer
    // it), those that go the reach without meeting anything.
    float open_to(Vec3 normal, Vec3 place) noexcept {
        if (options.occlusion_rays == 0 || casters.empty()) return 1;
        math::SplitMix64 random{math::mix64(math::mix64(options.occlusion_seed) + at_pixel)};
        const Vec3 lifted = leaving(place, normal);
        const Vec3 aside = math::normalized(math::cross(std::abs(normal.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, normal)), other = math::cross(normal, aside);
        std::uint32_t free = 0;
        for (std::uint32_t ray = 0; ray < options.occlusion_rays; ++ray) {
            const float first = static_cast<float>(math::unit24(random.next())), turn = static_cast<float>(math::unit24(random.next())) * 6.2831853f;
            const float out = std::sqrt(first);
            const Vec3 way = math::normalized(aside * (out * static_cast<float>(math::det::cos(static_cast<double>(turn)))) + other * (out * static_cast<float>(math::det::sin(static_cast<double>(turn)))) +
                                              normal * std::sqrt(std::max(1.0f - first, 0.0f)));
            const std::uint64_t before = stats->shadowed;
            const bool met = hidden_from(lifted, way, options.occlusion_reach);
            --stats->rays, stats->shadowed = before, ++stats->occlusion_rays;  // counted as what they are
            if (met) ++stats->occluded;
            else ++free;
        }
        return static_cast<float>(free) / static_cast<float>(options.occlusion_rays);
    }

    // How much of a lamp gets past what is between it and a place: all or none of a point, by the ray to it. A ball is
    // asked at points of the disc it shows the place, unlike at the pixels about it. One seen small (its radius under a
    // thirty-second of how far it is, its penumbra a few pixels at the most) at one, all or none as a point is. A larger one
    // first at four near its rim, a quarter turn apart, which anything covering a tenth of it or more sets apart, and
    // where they disagree at sixteen spread over it: its penumbra is a slope of sixteen steps, not one ray's yes or no.
    float seen_of(const Lamp& lamp, Vec3 lifted, Vec3 place, Vec3 normal, Vec3 along, float apart, bool closely = true) noexcept {
        if (!(lamp.radius > 0)) return hidden_from(lifted, along, apart) ? 0.0f : 1.0f;
        const int column = static_cast<int>(at_pixel % static_cast<std::uint64_t>(out.width)), row = static_cast<int>(at_pixel / static_cast<std::uint64_t>(out.width));
        const auto part = [](float value) { return value - std::floor(value); };
        // Unlike at the pixels about it, apart by where in the pixel the sample is, turned by the moment.
        const Vec2 draw{part(unevenly(column, row) + options.jitter.x + 0.5f + lamp.draw.x), part(unevenly(row + 31, column + 17) + options.jitter.y + 0.5f + lamp.draw.y)};
        const auto seen_at = [&](Vec2 at) {
            Vec3 to = on_ball(lamp.at, lamp.radius, place, at) - place;
            // Of what is under the surface's own horizon the part across the ball's middle is asked: how much of the
            // light the surface gets is the middle's to say, and a ray into the surface would only speckle where it grazes.
            if (!(math::dot(to, normal) > 0)) to = on_ball(lamp.at, lamp.radius, place, {1 - at.x, 1 - at.y}) - place;
            const float far = math::length(to);
            return !(far > 0 && hidden_from(lifted, to * (1.0f / far), far));
        };
        if (!closely || lamp.radius * ball_rays.small <= apart) return seen_at(draw) ? 1.0f : 0.0f;
        // The places asked of the sixteen: `count` from `first` on, turned about the square's sides by `turned`.
        Vec2 turned = draw;
        std::uint32_t first = 0, count = static_cast<std::uint32_t>(ball_rays.places.size());
        if (options.instants >= 2) {
            // One of the instants added: its share of them, turned without the jitter (`Options::instants`).
            turned = {part(unevenly(column, row) + 0.5f + lamp.draw.x), part(unevenly(row + 31, column + 17) + 0.5f + lamp.draw.y)};
            count = std::max(1u, (count + options.instants - 1) / options.instants), first = options.instant * count;
        } else {
            // Four places on the square's edge (the disc's rim), turned by the pixel's draw.
            const float along_side = ball_rays.span * (2 * draw.x - 1), near = ball_rays.near, far = ball_rays.far;
            const std::array<Vec2, 4> rim{Vec2{far, 0.5f + along_side / 2}, Vec2{0.5f - along_side / 2, far}, Vec2{near, 0.5f - along_side / 2}, Vec2{0.5f + along_side / 2, near}};
            int round = 0;
            for (const Vec2 at : rim) round += seen_at(at);
            if (round == 0 || round == 4) return round == 0 ? 0.0f : 1.0f;
        }
        int seen = 0;
        for (std::uint32_t nth = 0; nth < count; ++nth) {
            const auto& [across, up] = ball_rays.places[(first + nth) % ball_rays.places.size()];
            seen += seen_at({part(turned.x + static_cast<float>(across) / 16), part(turned.y + static_cast<float>(up) / 16)});
        }
        return static_cast<float>(seen) / static_cast<float>(count);
    }

    // `light`, and what the lamps send a matt surface beside it, each unless something is between.
    Vec3 falling(Vec3 light, Vec3 normal, Vec3 place, bool closely = true) noexcept {
        const Vec3 lifted = leaving(place, normal);
        for (const Lamp& lamp : lamps) {
            if (lamp.kind == scene::LightKind::sun) {
                const float facing = -math::dot(normal, lamp.toward);
                if (facing > 0 && !(options.shadows && !casters.empty() && hidden_from(lifted, -lamp.toward, std::numeric_limits<float>::max()))) light = light + lamp.colour * facing;
                continue;
            }
            const Vec3 to = lamp.at - place;
            const float apart = math::length(to);
            if (!(apart < lamp.range) || !(apart > 0)) continue;
            const Vec3 along = to * (1.0f / apart);
            const float facing = math::dot(normal, along);
            if (!(facing > 0)) continue;
            if (lamp.kind == scene::LightKind::spot && -math::dot(along, lamp.toward) < lamp.cone_cosine) continue;
            const float seen = options.shadows && !casters.empty() ? seen_of(lamp, lifted, place, normal, along, apart, closely) : 1.0f;
            if (!(seen > 0)) continue;
            const float near = 1.0f - (apart / lamp.range) * (apart / lamp.range);
            light = light + lamp.colour * (lamp.physical ? facing * lamp.physical_share(apart, along) : facing * near * near) * seen;
        }
        return light;
    }

    // The light of what a ray meets: what that gives off, and what the lights send it, taken as matt and of its own colour
    // (its pictures' where the mesh has its places in them). Nothing met: none.
    std::optional<Vec3> seen_along(Vec3 from, Vec3 way) noexcept {
        const geom::Ray ray{from, way};
        const Caster* met = nullptr;
        geom::RayHit hit{.item = 0, .distance = std::numeric_limits<float>::max()};
        geom::Ray within;
        for (const Caster& one : casters) {
            const std::optional<float> box = geom::meet(ray, one.bounds);
            if (!box || *box > hit.distance) continue;
            const geom::Ray own{math::point(one.back, from), math::direction(one.back, way)};
            if (const auto found = meet(own, *one.mesh, *one.tree, one.material, one.picture, hit.distance); found && found->distance < hit.distance) met = &one, hit = *found, within = own;
        }
        if (!met) return std::nullopt;
        const geom::Mesh& mesh = *met->mesh;
        const std::array<std::uint32_t, 3> corner{mesh.indices[hit.item * 3], mesh.indices[hit.item * 3 + 1], mesh.indices[hit.item * 3 + 2]};
        const Vec3 first = mesh.positions[corner[0]], second = mesh.positions[corner[1]], third = mesh.positions[corner[2]];
        const Vec3 face = math::cross(second - first, third - first), there = within.from + within.along * hit.distance;
        const float whole = math::dot(face, face);
        if (!(whole > 0)) return std::nullopt;
        const float by_second = math::dot(math::cross(there - first, third - first), face) / whole, by_third = math::dot(math::cross(second - first, there - first), face) / whole, by_first = 1 - by_second - by_third;
        const auto between = [&]<class T>(const std::vector<T>& each) { return each[corner[0]] * by_first + each[corner[1]] * by_second + each[corner[2]] * by_third; };
        const auto held = [&](std::size_t count) { return corner[0] < count && corner[1] < count && corner[2] < count; };
        const Vec3 own = held(mesh.normals.size()) ? between(mesh.normals) : face;
        Vec3 normal = math::normalized(math::direction(math::transposed(met->back), own));
        const bool turned = math::dot(normal, way) > 0;
        if (turned) normal = -normal;
        Vec3 colour{1, 1, 1}, gives{0, 0, 0};
        if (met->material) {
            const Material& other = *met->material;
            colour = other.base, gives = other.emissive;
            const std::vector<Vec2>& uvs = other.placing.base.set ? mesh.second_uvs : mesh.uvs;
            if (met->picture && held(uvs.size())) colour = math::scaled(colour, met->picture->at(other.placing.base.of(uvs[corner[0]] * by_first + uvs[corner[1]] * by_second + uvs[corner[2]] * by_third), 1));
            if (held(mesh.colours.size())) {
                const auto of = [&](std::size_t which) { return Vec3{mesh.colours[corner[which]].x, mesh.colours[corner[which]].y, mesh.colours[corner[which]].z}; };
                colour = math::scaled(colour, of(0) * by_first + of(1) * by_second + of(2) * by_third);
            }
            if (other.unlit) return colour + gives;
        }
        // The place met is rounded as a pixel's is, in the mesh's own space and taken to the world as its corners are.
        const Vec3 before = rounded;
        rounded = {0, 0, 0};
        if (held(mesh.normals.size())) {
            const Rounding smooth = rounding_of({first, second, third}, {mesh.normals[corner[0]], mesh.normals[corner[1]], mesh.normals[corner[2]]});
            rounded = math::direction(met->world, smooth.off(there, {by_first, by_second, by_third}, turned ? -1.0f : 1.0f));
        }
        const Vec3 light = falling(from_all_about(normal), normal, from + way * hit.distance, false);  // (seen mirrored: one ray a lamp)
        rounded = before;
        return math::scaled(colour, light) + gives;
    }

    // What a smooth surface shows of the things about it (`Options::reflection_rays`): the small faces a ray may leave by
    // are drawn among those the eye sees (Heitz, 2018), each ray's light by how much such a face mirrors.
    Vec3 shown_of_others(Vec3 normal, Vec3 place, Vec3 toward_eye) noexcept {
        if (options.reflection_rays == 0 || casters.empty() || material.roughness > options.reflection_rough) return {0, 0, 0};
        const float seen = math::dot(normal, toward_eye);
        if (!(seen > 0)) return {0, 0, 0};
        math::SplitMix64 random{math::mix64(math::mix64(options.occlusion_seed ^ reflection_stream) + at_pixel)};
        // The instants added take the stream's rays one after another, two numbers a ray (`Options::instants`).
        if (options.instants >= 2) random.state += math::golden * (std::uint64_t{2} * options.instant * options.reflection_rays);
        const Vec3  aside = math::normalized(math::cross(std::abs(normal.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, normal)), other = math::cross(normal, aside), lifted = leaving(place, normal);
        const float rough = std::clamp(material.roughness, 0.0f, 1.0f), spread = std::max(rough * rough, 1e-4f);
        const Vec3  eye_here{math::dot(toward_eye, aside), math::dot(toward_eye, other), seen};
        const Vec3  drawn = math::normalized(Vec3{eye_here.x * spread, eye_here.y * spread, eye_here.z});
        const float level = drawn.x * drawn.x + drawn.y * drawn.y;
        const Vec3  one = level > 1e-12f ? Vec3{-drawn.y, drawn.x, 0} * (1.0f / std::sqrt(level)) : Vec3{1, 0, 0}, two = math::cross(drawn, one);
        Vec3 out{0, 0, 0};
        for (std::uint32_t ray = 0; ray < options.reflection_rays; ++ray) {
            ++stats->reflection_rays;
            const float far = std::sqrt(static_cast<float>(math::unit24(random.next())));
            const double turn = static_cast<double>(math::unit24(random.next())) * math::det::two_pi;
            const float across = far * static_cast<float>(math::det::cos(turn)), shift = 0.5f * (1 + drawn.z);
            const float up = (1 - shift) * std::sqrt(std::max(0.0f, 1 - across * across)) + shift * far * static_cast<float>(math::det::sin(turn));
            const Vec3  on = one * across + two * up + drawn * std::sqrt(std::max(0.0f, 1 - across * across - up * up));
            const Vec3  small = math::normalized(Vec3{on.x * spread, on.y * spread, std::max(on.z, 1e-6f)});
            const float faced = math::dot(eye_here, small);
            const Vec3  leaves = small * (2 * faced) - eye_here;
            if (!(leaves.z > 0)) continue;
            const std::optional<Vec3> light = seen_along(lifted, aside * leaves.x + other * leaves.y + normal * leaves.z);
            if (!light) continue;
            ++stats->reflected;
            const float glance = 1 - std::max(faced, 0.0f), slant = (1 - leaves.z * leaves.z) / (leaves.z * leaves.z);
            out = out + math::scaled(math::scaled(*light, mirrors_at(material, glance * glance * glance * glance * glance, seen)), kept(material, seen)) * (2 / (1 + std::sqrt(1 + spread * spread * slant)));
        }
        return out * (1.0f / static_cast<float>(options.reflection_rays));
    }

    // What reaches a surface open to the sky by `open` of the ways about it: the open share — and, by the ways
    // that are shut, what the things in them send back, taken to be of the surface's own colour and lit as it
    // is (light going to and fro in a hollow: open / (1 − colour · (1 − open)), the form Jimenez and others
    // fitted in 2016). A dark surface's corner is dark; a light one's is filled by its own light.
    [[nodiscard]] Vec3 reaching(float open) const noexcept {
        if (open >= 1) return {1, 1, 1};
        const auto of = [&](float colour) { return open / (1.0f - std::clamp(colour, 0.0f, 0.98f) * (1.0f - open)); };
        return {of(material.base.x), of(material.base.y), of(material.base.z)};
    }

    // The light from everywhere: the picture's about this normal where the surroundings are a picture, else the
    // one constant.
    [[nodiscard]] Vec3 from_all_about(Vec3 normal) const noexcept {
        return options.environment.on && options.environment.picture ? options.environment.picture->falling(normal) : options.ambient;
    }

    Vec3 lit(Vec3 normal, Vec3 place) noexcept {
        if (material.unlit) return material.base + material.emissive;
        if (!material.matt()) return shone(normal, place);
        const Vec3 light = falling(math::scaled(from_all_about(normal), reaching(open_to(normal, place))) * shaded, normal, place);
        return math::scaled(material.base * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f)), light) + material.emissive;
    }

    // The same lights on a surface that is not matt: each light's share by `reflected`.
    Vec3 shone(Vec3 normal, Vec3 place) noexcept {
        const Vec3 toward_eye = math::normalized(eye - place);
        // With a picture the surface's own colour takes what falls on it and what it mirrors is `mirrored`'s
        // alone — by the surface's shade too, as glTF's occlusion is of all the light from about; without, the
        // constant is given to both (and the three colours mirrored besides).
        const bool pictured = options.environment.on && options.environment.picture;
        const Vec3 takes = pictured ? material.base * ((1.0f - std::clamp(material.metallic, 0.0f, 1.0f)) * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f))) : reflected_ambient(material);
        const float open = open_to(normal, place);
        // A clear coat: the same lights on a layer of its own over the surface (`Material::clearcoat`), mirroring
        // 4% head on, by its own normal and roughness; what comes up from under it is less by what it mirrors.
        const float coated = std::clamp(material.clearcoat, 0.0f, 1.0f);
        Material layer;
        layer.base = {0, 0, 0}, layer.roughness = material.clearcoat_roughness, layer.metallic = 0;
        Vec3 coat{0, 0, 0};
        const Vec3 under = math::scaled(math::scaled(takes, from_all_about(normal)), reaching(open)) * shaded;
        // A sheen: the fibres' own light, and what comes from under them less by what they take of an even light.
        const bool sheened = material.sheen.x > 0 || material.sheen.y > 0 || material.sheen.z > 0;
        Vec3 sheen{0, 0, 0};
        if (sheened) {
            // Under a picture: the sheen's own lobe asks it (`sheen_about`); else what falls on the surface times the
            // sheen's share of an even light.
            const Vec3 about = pictured ? sheen_about(*options.environment.picture, material.sheen_roughness, normal, toward_eye)
                                        : from_all_about(normal) * sheen_share(std::max(math::dot(normal, toward_eye), 0.0f), material.sheen_roughness);
            sheen = math::scaled(math::scaled(about, material.sheen), reaching(open)) * shaded;
        }
        Vec3 sent = coated > 0 || sheened ? under : under + material.emissive;
        const bool drawn = material.anisotropy > 0 && math::dot(drawn_out, drawn_out) > 0;
        if (options.environment.on) sent = sent + (drawn ? mirrored_drawn_out(material, options.environment, normal, drawn_out, toward_eye) : mirrored(material, options.environment, normal, toward_eye)) * (pictured ? shaded : 1.0f);
        sent = sent + shown_of_others(normal, place, toward_eye);
        const auto highlight = [&](const Lamp& lamp, Vec3 toward_light, float facing) {
            if (!lamp.highlight) return material.base * ((1.0f - std::clamp(material.metallic, 0.0f, 1.0f)) * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f)) * facing);
            return drawn ? reflected_drawn_out(material, normal, drawn_out, toward_eye, toward_light, facing) : reflected(material, normal, toward_eye, toward_light, facing);
        };
        if (coated > 0) {
            if (!pictured) coat = math::scaled(math::scaled(reflected_ambient(layer), from_all_about(coat_normal)), reaching(open)) * shaded;
            if (options.environment.on) coat = coat + mirrored(layer, options.environment, coat_normal, toward_eye) * (pictured ? shaded : 1.0f);
        }
        const Vec3 lifted = leaving(place, normal);
        for (const Lamp& lamp : lamps) {
            if (lamp.kind == scene::LightKind::sun) {
                const float facing = -math::dot(normal, lamp.toward), coat_facing = coated > 0 ? -math::dot(coat_normal, lamp.toward) : 0.0f;
                if (!(facing > 0) && !(coat_facing > 0)) continue;
                if (options.shadows && !casters.empty() && hidden_from(lifted, -lamp.toward, std::numeric_limits<float>::max())) continue;
                if (facing > 0) sent = sent + math::scaled(highlight(lamp, -lamp.toward, facing), lamp.colour);
                if (sheened && facing > 0) sheen = sheen + math::scaled(material.sheen, lamp.colour) * sheen_reflected(material.sheen_roughness, normal, toward_eye, -lamp.toward, facing);
                if (coat_facing > 0 && lamp.highlight) coat = coat + math::scaled(reflected(layer, coat_normal, toward_eye, -lamp.toward, coat_facing), lamp.colour);
                continue;
            }
            const Vec3 to = lamp.at - place;
            const float apart = math::length(to);
            // A ball that says what it shows is seen in a surface from any distance; its light ends at its range.
            const bool shows = lamp.highlight && lamp.radius > 0 && math::dot(lamp.radiance, lamp.radiance) > 0, reaches = apart < lamp.range;
            if (!(apart > 0) || (!reaches && !shows)) continue;
            const Vec3 along = to * (1.0f / apart);
            const float facing = math::dot(normal, along), coat_facing = coated > 0 ? math::dot(coat_normal, along) : 0.0f;
            if (!(facing > 0) && !(coat_facing > 0)) continue;
            if (lamp.kind == scene::LightKind::spot && -math::dot(along, lamp.toward) < lamp.cone_cosine) continue;
            const float seen = options.shadows && !casters.empty() ? seen_of(lamp, lifted, place, normal, along, apart) : 1.0f;
            if (!(seen > 0)) continue;
            const float near = 1.0f - (apart / lamp.range) * (apart / lamp.range);
            Vec3 arriving = reaches ? lamp.colour * (lamp.physical ? lamp.physical_share(apart, along) : near * near) : Vec3{0, 0, 0};
            const float edge = lamp.kind == scene::LightKind::spot ? soft_edge(lamp.cone_cosine, lamp.inner_cosine, -math::dot(along, lamp.toward)) : 1.0f;
            std::optional<Vec3> shine = lamp.highlight ? ball_shine(lamp.radiance, lamp.physical, lamp.radius, apart, edge, arriving) : std::nullopt;
            // What gets past what is between, of the light and of the ball as it is mirrored.
            arriving = arriving * seen;
            if (shine) *shine = *shine * seen;
            if (facing > 0) {
                if (shine) {
                    const Vec3 matt_share = material.base * ((1.0f - std::clamp(material.metallic, 0.0f, 1.0f)) * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f)) * facing);
                    sent = sent + math::scaled(matt_share, arriving) + math::scaled(of_ball(material, normal, drawn ? drawn_out : Vec3{0, 0, 0}, toward_eye, to, lamp.radius), *shine);
                } else {
                    sent = sent + math::scaled(highlight(lamp, along, facing), arriving);
                }
            }
            if (sheened && facing > 0) sheen = sheen + math::scaled(material.sheen, arriving) * sheen_reflected(material.sheen_roughness, normal, toward_eye, along, facing);
            if (coat_facing > 0 && lamp.highlight)
                coat = coat + (shine ? math::scaled(of_ball(layer, coat_normal, {0, 0, 0}, toward_eye, to, lamp.radius), *shine) : math::scaled(reflected(layer, coat_normal, toward_eye, along, coat_facing), arriving));
        }
        if (!(coated > 0) && !sheened) return sent;
        if (sheened) {
            const float brightest = std::max({material.sheen.x, material.sheen.y, material.sheen.z});
            sent = sent * (1.0f - brightest * sheen_share(std::max(math::dot(normal, toward_eye), 0.0f), material.sheen_roughness)) + sheen;
        }
        if (!(coated > 0)) return material.emissive + sent;
        // How much the coat mirrors of the eye's way (Schlick, 4% head on): that much less comes up through it.
        const float glance = 1.0f - std::clamp(math::dot(coat_normal, toward_eye), 0.0f, 1.0f), glance5 = glance * glance * glance * glance * glance;
        const float coat_mirrors = 0.04f + 0.96f * glance5;
        return material.emissive + sent * (1.0f - coated * coat_mirrors) + coat * coated;
    }

    // One triangle, its corners inside the view's volume, filled in the rows `from_row` … `to_row` (none of them, where
    // `to_row` is the lower). The rows of the frame it covers, where it faces the view (the first above the last where no
    // column of it does); nothing where it does not.
    std::optional<std::array<int, 2>> fill(const Corner& first, const Corner& second, const Corner& third, int from_row, int to_row) noexcept {
        // Counter-clockwise as seen is its front. With y down that is a negative area by the rule below, so the
        // corners are taken the other way round: a front is above 0, and "inside" is above 0 for every edge.
        // An instance its place mirrors (a negative scale) shows its fronts the other way round.
        std::array<const Corner*, 3> corners{&first, turned_over ? &second : &third, turned_over ? &third : &second};
        // For a normal picture (the surface's or its clear coat's) on a mesh with no tangents: the way the surface
        // goes as the picture's first coordinate grows, and against its second (up the picture), from this
        // triangle's own corners.
        const bool tangents = !(first.tangent.x == 0 && first.tangent.y == 0 && first.tangent.z == 0);
        std::array<Vec3, 2> bent{};
        if ((normal_picture || coat_normal_picture || own.anisotropy > 0) && !tangents) {
            const Vec3 one = corners[1]->place - corners[0]->place, two = corners[2]->place - corners[0]->place;
            const Placing& laid_so = own.placing.normal;
            const Vec2 first_uv = set_of(corners[0]->uv, laid_so.set), second_uv = set_of(corners[1]->uv, laid_so.set), third_uv = set_of(corners[2]->uv, laid_so.set);
            const Vec2 uv_one = laid_so.moved({second_uv.x - first_uv.x, second_uv.y - first_uv.y}), uv_two = laid_so.moved({third_uv.x - first_uv.x, third_uv.y - first_uv.y});
            const float turn = uv_one.x * uv_two.y - uv_two.x * uv_one.y;
            if (turn != 0) bent = {(one * uv_two.y - two * uv_one.y) * (1.0f / turn), (one * uv_two.x - two * uv_one.x) * (1.0f / turn)};
        }
        std::array<double, 3> x{}, y{};
        std::array<float, 3> z{}, inverse{};
        // A corner kept to the device's precision (`subpixel_bits`), counted in 1/256 of a pixel all the same.
        const double kept = std::ldexp(1.0, static_cast<int>(std::clamp(options.subpixel_bits, 1u, 8u))), step = 256.0 / kept;
        for (int index = 0; index < 3; ++index) {
            const Vec4 clip = aside * corners[index]->clip;
            inverse[index] = 1.0f / clip.w;
            z[index] = clip.z * inverse[index];
            // The screen, y down, in 1/256 of a pixel: whole numbers, so the edges below are exact.
            x[index] = std::floor((static_cast<double>(clip.x * inverse[index]) * 0.5 + 0.5) * out.width * kept + 0.5) * step;
            y[index] = std::floor((0.5 - static_cast<double>(clip.y * inverse[index]) * 0.5) * out.height * kept + 0.5) * step;
        }
        double area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
        if (area < 0 && own.two_sided) {
            // Seen from behind and to be seen: the same triangle gone round the other way.
            std::swap(corners[1], corners[2]), std::swap(x[1], x[2]), std::swap(y[1], y[2]), std::swap(z[1], z[2]), std::swap(inverse[1], inverse[2]);
            area = -area;
        }
        if (!(area > 0)) return std::nullopt;  // seen from behind, or no area
        const int left = std::max(0, static_cast<int>(std::floor(std::min({x[0], x[1], x[2]}) / 256.0)));
        const int right = std::min(out.width - 1, static_cast<int>(std::floor(std::max({x[0], x[1], x[2]}) / 256.0)));
        const int first_row = std::max(0, static_cast<int>(std::floor(std::min({y[0], y[1], y[2]}) / 256.0)));
        const int last_row = std::min(out.height - 1, static_cast<int>(std::floor(std::max({y[0], y[1], y[2]}) / 256.0)));
        const std::array<int, 2> rows{left <= right ? first_row : out.height, left <= right ? last_row : -1};
        const int top = std::max(first_row, from_row), bottom = std::min(last_row, to_row);
        if (top > bottom) return rows;
        // An edge from `a` to `b` and a point: above 0 inside. On the edge itself the pixel is the triangle's only
        // where the edge is its top or its left — so of two triangles that share an edge exactly one has it.
        const auto edge = [&](int a, int b, double px, double py) { return (x[b] - x[a]) * (py - y[a]) - (y[b] - y[a]) * (px - x[a]); };
        const auto owns = [&](int a, int b) { return y[b] < y[a] || (y[b] == y[a] && x[b] > x[a]); };
        const std::array<bool, 3> owned{owns(1, 2), owns(2, 0), owns(0, 1)};
        const auto covers = [&](const std::array<double, 3>& weight) {
            return (weight[0] > 0 || (weight[0] == 0 && owned[0])) && (weight[1] > 0 || (weight[1] == 0 && owned[1])) && (weight[2] > 0 || (weight[2] == 0 && owned[2]));
        };
        const auto nearer = [&](float depth, float there) { return options.reversed_depth ? depth > there : depth < there; };
        // How each edge's weight, and the depth, at a pixel's four places differ from its middle's; and how far inside each edge
        // the middle must be for all four to be.
        std::array<std::array<double, 3>, 4> beside{};
        std::array<float, 4> deeper{};
        std::array<double, 3> within{};
        if (looks)
            for (std::size_t place = 0; place < 4; ++place) {
                const double dx = looks_of_four[place].x * 256.0, dy = looks_of_four[place].y * 256.0;
                const auto differs = [&](int a, int b) { return (x[b] - x[a]) * dy - (y[b] - y[a]) * dx; };
                beside[place] = {differs(1, 2), differs(2, 0), differs(0, 1)};
                const std::array<double, 3> deep = options.looks_mirrored ? std::array{(x[2] - x[1]) * dy + (y[2] - y[1]) * dx, (x[0] - x[2]) * dy + (y[0] - y[2]) * dx, (x[1] - x[0]) * dy + (y[1] - y[0]) * dx} : beside[place];
                deeper[place] = static_cast<float>((deep[0] * z[0] + deep[1] * z[1] + deep[2] * z[2]) / area);
                for (std::size_t index = 0; index < 3; ++index) within[index] = std::max(within[index], -beside[place][index]);
            }
        // (Where nothing casts, no ray leaves a surface.)
        const Rounding rounding = casters.empty() ? Rounding{}
                                                  : rounding_of({corners[0]->place, corners[1]->place, corners[2]->place},
                                                                {corners[0]->normal, corners[1]->normal, corners[2]->normal});
        for (int row = top; row <= bottom; ++row) {
            const double middle_y = row * 256.0 + 128.0;
            for (int column = left; column <= right; ++column) {
                const double middle_x = column * 256.0 + 128.0;
                std::array<double, 3> weight{edge(1, 2, middle_x, middle_y), edge(2, 0, middle_x, middle_y), edge(0, 1, middle_x, middle_y)};
                const std::size_t pixel = static_cast<std::size_t>(row) * out.width + column;
                const bool in = covers(weight);
                if (!in && !looks) continue;
                std::array<float, 3> share{static_cast<float>(weight[0] / area), static_cast<float>(weight[1] / area), static_cast<float>(weight[2] / area)};
                float depth = share[0] * z[0] + share[1] * z[1] + share[2] * z[2];
                // Whose the pixel is, how deep and which way it faces is its middle's to say; its light, that of the places in it.
                const bool middle = in && nearer(depth, out.depth[pixel]);
                std::uint8_t places = 0;
                std::array<float, 4> depths{};
                if (looks) {
                    const bool all = weight[0] > within[0] && weight[1] > within[1] && weight[2] > within[2];
                    const std::array<float, 4>& there = looks->depth[pixel];
                    for (std::size_t place = 0; place < 4; ++place) {
                        if (!all && !covers({weight[0] + beside[place][0], weight[1] + beside[place][1], weight[2] + beside[place][2]})) continue;
                        depths[place] = depth + deeper[place];
                        if (nearer(depths[place], there[place])) places = static_cast<std::uint8_t>(places | 1u << place);
                    }
                }
                if (!middle && places == 0) {
                    stats->hidden += in;
                    continue;
                }
                // Worked out once, at the middle; where the triangle has not got it, at the first of the places it has.
                double px = middle_x, py = middle_y;
                if (!in) {
                    const auto first_place = static_cast<std::size_t>(std::countr_zero(places));
                    for (std::size_t index = 0; index < 3; ++index) weight[index] += beside[first_place][index];
                    px += looks_of_four[first_place].x * 256.0, py += looks_of_four[first_place].y * 256.0;
                    share = {static_cast<float>(weight[0] / area), static_cast<float>(weight[1] / area), static_cast<float>(weight[2] / area)};
                    depth = depths[first_place];
                }
                // What varies across the surface varies with 1/w across the screen.
                const std::array<float, 3> scaled{share[0] * inverse[0], share[1] * inverse[1], share[2] * inverse[2]};
                const float whole = 1.0f / (scaled[0] + scaled[1] + scaled[2]);
                const std::array<float, 3> part{scaled[0] * whole, scaled[1] * whole, scaled[2] * whole};
                Vec3 normal = math::normalized(corners[0]->normal * part[0] + corners[1]->normal * part[1] + corners[2]->normal * part[2]);
                const Vec3 place = corners[0]->place * part[0] + corners[1]->place * part[1] + corners[2]->place * part[2];
                // A surface seen from both sides faces the eye wherever it is seen: by its own normal at the pixel,
                // whichever way round its triangle goes (what a device's shader can ask as well).
                const bool turned_about = own.two_sided && math::dot(normal, eye - place) < 0;
                if (turned_about) normal = normal * -1.0f;
                const Vec4 before{corners[0]->before.x * part[0] + corners[1]->before.x * part[1] + corners[2]->before.x * part[2],
                                  corners[0]->before.y * part[0] + corners[1]->before.y * part[1] + corners[2]->before.y * part[2], 0,
                                  corners[0]->before.w * part[0] + corners[1]->before.w * part[1] + corners[2]->before.w * part[2]};
                Vec2 moved{0, 0};
                if (!still && before.w > 0) {
                    const float was_x = (before.x / before.w * 0.5f + 0.5f) * static_cast<float>(out.width), was_y = (0.5f - before.y / before.w * 0.5f) * static_cast<float>(out.height);
                    // The sample is `jitter` aside of the pixel's middle; the surface there, seen without it, is not.
                    moved = {static_cast<float>(column) + 0.5f - options.jitter.x - was_x, static_cast<float>(row) + 0.5f - options.jitter.y - was_y};
                }
                float hides = own.opacity;  // how much of what is behind it the surface hides here
                if (coloured) {
                    const auto at = [&](float Vec4::* part_of) { return (*corners[0]).colour.*part_of * part[0] + (*corners[1]).colour.*part_of * part[1] + (*corners[2]).colour.*part_of * part[2]; };
                    material.base = math::scaled(base, Vec3{at(&Vec4::x), at(&Vec4::y), at(&Vec4::z)}), hides = own.opacity * at(&Vec4::w);
                }
                coat_normal = normal;
                Vec3 drawn_said{1, 0.5f, 1};  // the anisotropy picture's say here: along the tangent, whole
                if (texture || surface || normal_picture || glow || shade || clearness || thick || coat || coat_rough || coat_normal_picture || sheen_picture || anisotropy_picture || film || film_thick) {
                    // The surface's place in the picture here, a pixel to the right and a pixel down: how many texels
                    // a pixel covers is how far apart they are.
                    const auto uv_at = [&](double at_x, double at_y) {
                        const std::array<float, 3> there{static_cast<float>(edge(1, 2, at_x, at_y) / area) * inverse[0], static_cast<float>(edge(2, 0, at_x, at_y) / area) * inverse[1],
                                                         static_cast<float>(edge(0, 1, at_x, at_y) / area) * inverse[2]};
                        const float all = 1.0f / (there[0] + there[1] + there[2]);
                        const auto of = [&](float Vec4::* part_of) { return ((*corners[0]).uv.*part_of * there[0] + (*corners[1]).uv.*part_of * there[1] + (*corners[2]).uv.*part_of * there[2]) * all; };
                        return Vec4{of(&Vec4::x), of(&Vec4::y), of(&Vec4::z), of(&Vec4::w)};
                    };
                    // The differences are taken as a device takes them: within the pixel's own two by two (columns
                    // and rows paired from the first), so an odd pixel looks back to its pair and an even one ahead.
                    const double to_pair_x = column % 2 ? -256.0 : 256.0, to_pair_y = row % 2 ? -256.0 : 256.0;
                    const Vec4 here_both = uv_at(px, py), beside = uv_at(px + to_pair_x, py), below = uv_at(px, py + to_pair_y);
                    const float way_x = column % 2 ? -1.0f : 1.0f, way_y = row % 2 ? -1.0f : 1.0f;
                    const Vec4 across_both{(beside.x - here_both.x) * way_x, (beside.y - here_both.y) * way_x, (beside.z - here_both.z) * way_x, (beside.w - here_both.w) * way_x};
                    const Vec4 along_both{(below.x - here_both.x) * way_y, (below.y - here_both.y) * way_y, (below.z - here_both.z) * way_y, (below.w - here_both.w) * way_y};
                    // A picture's place here and its two differences, as its placing lays it.
                    struct Place {
                        Vec2 here, across, along;
                    };
                    const auto laid = [&](const Placing& placing) {
                        return Place{placing.of(set_of(here_both, placing.set)), placing.moved(set_of(across_both, placing.set)), placing.moved(set_of(along_both, placing.set))};
                    };
                    if (texture) {
                        const Place at = laid(own.placing.base);
                        const Texture::Seen there = texture->seen(at.here, at.across, at.along);
                        material.base = math::scaled(coloured ? material.base : base, there.light), hides *= there.cover;
                    }
                    if (own.cutout > 0 && hides < own.cutout) {
                        ++stats->cut;
                        continue;
                    }
                    if (surface) {
                        const Place at = laid(own.placing.surface);
                        const Vec3 said = surface->over(at.here, at.across, at.along);
                        material.roughness = own.roughness * said.y, material.metallic = own.metallic * said.z;
                    }
                    if (glow) {
                        const Place at = laid(own.placing.glow);
                        material.emissive = math::scaled(own.emissive, glow->over(at.here, at.across, at.along));
                    }
                    if (clearness) {
                        const Place at = laid(own.placing.clearness);
                        material.transmission = own.transmission * clearness->over(at.here, at.across, at.along).x;
                    }
                    if (thick) {
                        const Place at = laid(own.placing.thick);
                        material.thickness = own.thickness * thick->over(at.here, at.across, at.along).y;
                    }
                    if (shade) {
                        const Place at = laid(own.placing.shade);
                        shaded = 1.0f + own.shade_strength * (shade->over(at.here, at.across, at.along).x - 1.0f);
                    }
                    // A normal picture's say about `about`: the picture's three ways in the world here — along it (the
                    // mesh's tangent, or the way the surface goes as the picture's first coordinate grows), up it, and
                    // out (the normal) — and the normal it turns them to.
                    const auto bent_by = [&](const Texture& picture, const Placing& placing, float scale, Vec3 about) {
                        Vec3 right_way = bent[0], up_way = bent[1];
                        if (tangents) {
                            const Vec3 said{corners[0]->tangent.x * part[0] + corners[1]->tangent.x * part[1] + corners[2]->tangent.x * part[2],
                                            corners[0]->tangent.y * part[0] + corners[1]->tangent.y * part[1] + corners[2]->tangent.y * part[2],
                                            corners[0]->tangent.z * part[0] + corners[1]->tangent.z * part[1] + corners[2]->tangent.z * part[2]};
                            right_way = said, up_way = math::cross(about, said) * corners[0]->tangent.w;
                        }
                        right_way = right_way - about * math::dot(about, right_way);
                        if (!(math::dot(right_way, right_way) > 0)) return about;
                        right_way = math::normalized(right_way);
                        const Vec3 other = math::cross(about, right_way);
                        up_way = math::dot(other, up_way) < 0 ? other * -1.0f : other;
                        const Place at = laid(placing);
                        const Vec3 said = picture.over(at.here, at.across, at.along);
                        const Vec3 way{(said.x * 2 - 1) * scale, (said.y * 2 - 1) * scale, said.z * 2 - 1};
                        const Vec3 turned = right_way * way.x + up_way * way.y + about * way.z;
                        return math::dot(turned, turned) > 0 ? math::normalized(turned) : about;
                    };
                    if (coat) {
                        const Place at = laid(own.placing.coat);
                        material.clearcoat = own.clearcoat * coat->over(at.here, at.across, at.along).x;
                    }
                    if (coat_rough) {
                        const Place at = laid(own.placing.coat_rough);
                        material.clearcoat_roughness = own.clearcoat_roughness * coat_rough->over(at.here, at.across, at.along).y;
                    }
                    if (film) {
                        const Place at = laid(own.placing.film);
                        material.iridescence = own.iridescence * film->over(at.here, at.across, at.along).x;
                    }
                    if (film_thick) {
                        const Place at = laid(own.placing.film_thick);
                        material.film_thickness = own.film_thinnest + (own.film_thickness - own.film_thinnest) * film_thick->over(at.here, at.across, at.along).y;
                    }
                    if (anisotropy_picture) {
                        const Place at = laid(own.placing.anisotropy);
                        drawn_said = anisotropy_picture->over(at.here, at.across, at.along);
                    }
                    if (sheen_picture) {
                        const Place at = laid(own.placing.sheen);
                        material.sheen = math::scaled(own.sheen, sheen_picture->over(at.here, at.across, at.along));
                    }
                    // The coat's normal is the surface's own, before its normal picture — or its own picture's.
                    if (coat_normal_picture) coat_normal = bent_by(*coat_normal_picture, own.placing.coat_normal, own.coat_normal_scale, normal);
                    if (normal_picture) normal = bent_by(*normal_picture, own.placing.normal, own.normal_scale, normal);
                    ++stats->textured;
                }
                if (own.cutout > 0 && hides < own.cutout) {  // with no picture: the material's own opacity alone
                    ++stats->cut;
                    continue;
                }
                if (laid && !(hides > 0)) continue;  // seen through wholly: nothing of it
                if (!laid) ++stats->written;
                at_pixel = pixel;
                // The way the highlight is drawn out along: the tangent (the mesh's, or the way the picture's first
                // coordinate grows) turned by the material's rotation and its picture's way, in the surface.
                drawn_out = {0, 0, 0};
                if (own.anisotropy > 0) {
                    material.anisotropy = own.anisotropy * drawn_said.z;
                    Vec3 right_way = bent[0], up_way = bent[1];
                    if (tangents) {
                        right_way = {corners[0]->tangent.x * part[0] + corners[1]->tangent.x * part[1] + corners[2]->tangent.x * part[2],
                                     corners[0]->tangent.y * part[0] + corners[1]->tangent.y * part[1] + corners[2]->tangent.y * part[2],
                                     corners[0]->tangent.z * part[0] + corners[1]->tangent.z * part[1] + corners[2]->tangent.z * part[2]};
                        up_way = math::cross(normal, right_way) * corners[0]->tangent.w;
                    }
                    right_way = right_way - normal * math::dot(normal, right_way);
                    if (math::dot(right_way, right_way) > 0) {
                        right_way = math::normalized(right_way);
                        const Vec3 other = math::cross(normal, right_way);
                        up_way = math::dot(other, up_way) < 0 ? other * -1.0f : other;
                        const Vec2 said{drawn_said.x * 2 - 1, drawn_said.y * 2 - 1};
                        const float turn_cos = static_cast<float>(math::det::cos(static_cast<double>(own.anisotropy_rotation))), turn_sin = static_cast<float>(math::det::sin(static_cast<double>(own.anisotropy_rotation)));
                        const Vec2 way{said.x * turn_cos - said.y * turn_sin, said.x * turn_sin + said.y * turn_cos};
                        const Vec3 along = right_way * way.x + up_way * way.y;
                        if (math::dot(along, along) > 0) drawn_out = math::normalized(along);
                    }
                }
                rounded = rounding.off(place, part, turned_about ? -1.0f : 1.0f);
                Vec3 colour = lit(normal, place);
                float clear = 0;  // how much of the background shows through it
                if (behind && !material.unlit) {
                    const ComeThrough came = transmitted(normal, place, {(static_cast<float>(column) + 0.5f) / static_cast<float>(out.width), (static_cast<float>(row) + 0.5f) / static_cast<float>(out.height)});
                    colour = colour + came.light + backdrop(options, column, row, out.width, out.height) * came.clear, clear = came.clear;
                }
                if (fog) {
                    const Vec3 to = place - eye;
                    const float apart = math::length(to);
                    const Vec3 way = apart > 0 ? to * (1.0f / apart) : Vec3{};
                    const float share = apart > 0 ? through(options.fog, eye, way, apart) : 1.0f;
                    const Vec3 into = !options.fog.into_background ? options.fog.colour : pictured_behind(options) && apart > 0 ? options.environment.picture->toward(way) : backdrop(options, column, row, out.width, out.height);
                    colour = into + (colour - into) * share;
                    ++stats->fogged;
                }
                if (laid) {
                    ++stats->through;
                    // (Of a pixel it covers in part, it hides so much less.)
                    const float covered = looks ? 0.25f * static_cast<float>(std::popcount(places)) : 1.0f;
                    if (covered > 0) laid->push_back({{static_cast<std::uint32_t>(pixel), id, depth, std::min(hides, 1.0f) * covered}, colour, static_cast<std::uint32_t>(laid->size())});
                    continue;
                }
                if (middle) out.depth[pixel] = depth, out.normal[pixel] = normal, out.velocity[pixel] = moved, out.ids[pixel] = id;
                if (looks) {
                    if (places == 0b1111) {
                        looks->depth[pixel] = depths, looks->met[pixel] = 0;
                        out.light[pixel] = colour, out.clear[pixel] = clear;
                        continue;
                    }
                    if (places == 0) continue;
                    std::uint32_t& met = looks->met[pixel];
                    if (met == 0) {
                        const Vec3 there = out.light[pixel];
                        const float shows = out.clear[pixel];
                        set_apart->push_back({{there, there, there, there}, {shows, shows, shows, shows}});
                        met = static_cast<std::uint32_t>(set_apart->size());
                    }
                    Looks::Apart& apart = (*set_apart)[met - 1];
                    for (std::size_t place = 0; place < 4; ++place)
                        if (places >> place & 1u) looks->depth[pixel][place] = depths[place], apart.light[place] = colour, apart.clear[place] = clear;
                    continue;
                }
                out.light[pixel] = colour, out.clear[pixel] = clear;
                out.colour[pixel * 4] = encoded(colour.x), out.colour[pixel * 4 + 1] = encoded(colour.y), out.colour[pixel * 4 + 2] = encoded(colour.z), out.colour[pixel * 4 + 3] = 255;
            }
        }
        return rows;
    }
};

Vec4 moved(const Mat4& matrix, Vec3 point) noexcept { return matrix * Vec4{point, 1.0f}; }

constexpr int band_rows = 8;  // rows a thread takes at a time: few enough that a slow band does not leave the others idle

// A band's counts of its pixels, added to the frame's.
void add(Stats& frame, const Stats& band) noexcept {
    frame.written += band.written, frame.hidden += band.hidden, frame.cut += band.cut, frame.through += band.through;
    frame.reflection_rays += band.reflection_rays, frame.reflected += band.reflected, frame.rays += band.rays, frame.shadowed += band.shadowed;
    frame.occlusion_rays += band.occlusion_rays, frame.occluded += band.occluded, frame.textured += band.textured, frame.fogged += band.fogged;
}

// A draw as its pixels are worked out: the Raster's say for it, and what puts its corners where they are.
struct Drawing {
    Raster            raster;
    std::uint32_t     number = 0;  // its place in `extracted.draws`
    const geom::Mesh* mesh = nullptr;
    const geom::Mesh* was = nullptr;  // bent since the frame before: where its corners were
    Mat4              world, to_clip, before, for_normals;
};
// A triangle of a draw that reaches a band.
struct Binned {
    std::uint32_t drawing = 0, cluster = 0, first = 0;
};

}  // namespace

namespace {

// What `AtMost` holds this thread's sharing to (0: nothing does).
thread_local unsigned at_most = 0;

// The process's helpers: each takes indices of whatever job has some left and room for it, until none has. A job is its
// caller's, on the caller's stack: the caller takes it out of the list and waits for the helpers in it to leave.
class Crew {
public:
    struct Job {
        void                   (*work)(const void*, std::size_t) = nullptr;
        const void*              with = nullptr;
        std::size_t              count = 0;
        unsigned                 most = 0;    // helpers it wants
        unsigned                 held = 0;    // the caller's `at_most`, which its helpers share by too
        unsigned                 inside = 0;  // helpers in it (under the crew's lock)
        std::atomic<std::size_t> next{0};
        Job*                     after = nullptr;
    };
    static void take(Job& job) {
        for (std::size_t index = job.next++; index < job.count; index = job.next++) job.work(job.with, index);
    }
    void run(Job& job) {
        {
            const std::scoped_lock lock(mutex_);
            if (helpers_.empty()) {
                const unsigned threads = std::max(1u, std::thread::hardware_concurrency()) - 1;
                helpers_.reserve(threads);
                for (unsigned helper = 0; helper < threads; ++helper) helpers_.emplace_back([this](std::stop_token stop) { help(stop); });
            }
            job.after = jobs_, jobs_ = &job;
        }
        for (unsigned woken = 0; woken < job.most && woken < helpers_.size(); ++woken) wake_.notify_one();
        take(job);
        std::unique_lock lock(mutex_);
        for (Job** link = &jobs_; *link; link = &(*link)->after)
            if (*link == &job) {
                *link = job.after;
                break;
            }
        left_.wait(lock, [&] { return job.inside == 0; });
    }
    ~Crew() {
        for (std::jthread& helper : helpers_) helper.request_stop();
        wake_.notify_all();
    }

private:
    [[nodiscard]] Job* wanting() const noexcept {
        for (Job* job = jobs_; job; job = job->after)
            if (job->inside < job->most && job->next.load() < job->count) return job;
        return nullptr;
    }
    void help(std::stop_token stop) {
        std::unique_lock lock(mutex_);
        while (true) {
            Job* job = nullptr;
            if (!wake_.wait(lock, stop, [&] { return (job = wanting()) != nullptr; })) return;
            ++job->inside;
            lock.unlock();
            at_most = job->held;
            take(*job);
            at_most = 0;
            lock.lock();
            if (--job->inside == 0) left_.notify_all();
        }
    }

    std::mutex                  mutex_;
    std::condition_variable_any wake_, left_;
    Job*                        jobs_ = nullptr;
    std::vector<std::jthread>   helpers_;  // last: ended before what they use
};

// How many threads of the program are sharing work here now. Where frames are drawn on many threads at once (a film's,
// a studio a thread), each has its part of the machine and not all of it: helpers would only contend.
std::atomic<unsigned> callers{0};
struct Caller {
    // A thread counts once, however work shared within its own work is shared on.
    static inline thread_local unsigned within = 0;
    Caller() noexcept {
        if (within++ == 0) callers.fetch_add(1, std::memory_order_relaxed);
    }
    ~Caller() {
        if (--within == 0) callers.fetch_sub(1, std::memory_order_relaxed);
    }
};

}  // namespace

void share_among(std::size_t count, unsigned workers, void (*work)(const void*, std::size_t), const void* with) {
    const unsigned machine = threads_here ? std::max(1u, std::thread::hardware_concurrency()) : 1;
    std::size_t asked = std::min<std::size_t>(workers == 0 || !threads_here ? machine : std::min(workers, machine), count);
    if (at_most != 0) asked = std::min<std::size_t>(asked, at_most);
    // Counted till the work is done, shared or not: one that does it alone has its core all the same.
    [[maybe_unused]] const Caller caller;
    if constexpr (threads_here) {
        asked = std::min<std::size_t>(asked, std::max(1u, machine / std::max(1u, callers.load(std::memory_order_relaxed))));
        if (asked > 1) {
            static Crew crew;
            Crew::Job job{work, with, count, static_cast<unsigned>(asked - 1), at_most};
            crew.run(job);
            return;
        }
    }
    for (std::size_t index = 0; index < count; ++index) work(with, index);
}

AtMost::AtMost(unsigned most) noexcept : before_(std::exchange(at_most, most)) {}
AtMost::~AtMost() { at_most = before_; }

void Targets::resize(int new_width, int new_height) {
    width = std::max(new_width, 0), height = std::max(new_height, 0);
    const std::size_t pixels = static_cast<std::size_t>(width) * height;
    colour.resize(pixels * 4), light.resize(pixels), depth.resize(pixels), normal.resize(pixels), velocity.resize(pixels), ids.resize(pixels), clear.resize(pixels);
}

Placing Placing::made(Vec2 offset, float turn, Vec2 scale, std::uint8_t set) noexcept {
    const float cosine = static_cast<float>(math::det::cos(static_cast<double>(turn))), sine = static_cast<float>(math::det::sin(static_cast<double>(turn)));
    return {{cosine * scale.x, sine * scale.y, offset.x}, {-sine * scale.x, cosine * scale.y, offset.y}, set};
}

Vec3 on_ball(Vec3 at, float radius, Vec3 place, Vec2 draw) noexcept {
    const Vec3 to = at - place;
    const float apart = math::length(to);
    if (!(apart > 0)) return at;
    const Vec3 along = to * (1.0f / apart);
    const Vec3 aside = math::normalized(math::cross(std::abs(along.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, along)), other = math::cross(along, aside);
    // The square onto the disc, its rings onto the disc's (Shirley and Chiu, 1997).
    const float one = 2 * draw.x - 1, two = 2 * draw.y - 1;
    float out = 0, turn = 0;
    if (one != 0 || two != 0) {
        if (std::abs(one) > std::abs(two)) out = one, turn = 0.7853981634f * (two / one);
        else out = two, turn = 1.5707963268f - 0.7853981634f * (one / two);
    }
    const float right = out * static_cast<float>(math::det::cos(static_cast<double>(turn))), up = out * static_cast<float>(math::det::sin(static_cast<double>(turn)));
    // It shines from its surface: the point where the way to that part of the disc comes to the ball.
    const Vec3 way = math::normalized(to + (aside * right + other * up) * radius);
    const float toward = math::dot(way, to), miss = std::max(0.0f, apart * apart - toward * toward);
    return place + way * std::max(0.0f, toward - std::sqrt(std::max(0.0f, radius * radius - miss)));
}

LampShape lamp_shape(const scene::Light& light) noexcept {
    LampShape shape;
    shape.physical = light.falloff == scene::Falloff::physical;
    shape.colour = shape.physical ? light.colour * static_cast<float>(static_cast<double>(light.intensity) / math::det::pi) : light.colour * light.intensity;
    shape.cone_cosine = static_cast<float>(math::det::cos(static_cast<double>(light.cone)));
    if (shape.physical && light.inner_cone >= 0 && light.inner_cone < light.cone) shape.inner_cosine = static_cast<float>(math::det::cos(static_cast<double>(light.inner_cone)));
    return shape;
}
float physical_reach(float range, float apart) noexcept {
    const float share = apart / range, fourth = share * share * share * share;
    const float window = std::clamp(1.0f - fourth, 0.0f, 1.0f);
    return window * window / std::max(apart * apart, 1e-4f);
}
float soft_edge(float cone_cosine, float inner_cosine, float cosine) noexcept {
    if (!(inner_cosine <= 1)) return cosine >= cone_cosine ? 1.0f : 0.0f;
    const float share = std::clamp((cosine - cone_cosine) / std::max(inner_cosine - cone_cosine, 1e-6f), 0.0f, 1.0f);
    return share * share;
}
Mirrors mirrors_of(const Material& material) noexcept {
    const float metal = std::clamp(material.metallic, 0.0f, 1.0f), strength = std::clamp(material.specular, 0.0f, 1.0f);
    // Worked out in double: at an index of 1.5 exactly the float nearest 4%.
    const double ratio = (static_cast<double>(material.ior) - 1.0) / (static_cast<double>(material.ior) + 1.0);
    const float own = static_cast<float>(ratio * ratio);
    const Vec3 dielectric{std::min(own * material.specular_colour.x, 1.0f) * strength, std::min(own * material.specular_colour.y, 1.0f) * strength, std::min(own * material.specular_colour.z, 1.0f) * strength};
    return {dielectric * (1.0f - metal) + material.base * metal, 1.0f - (1.0f - strength) * (1.0f - metal)};
}
Vec3 film_mirrors(float film_ior, float thickness, float seen, Vec3 head_on) noexcept {
    const auto square = [](double value) { return value * value; };
    const auto schlick = [](double head, double cosine) { const double glance = 1.0 - cosine; return head + (1.0 - head) * glance * glance * glance * glance * glance; };
    const double outside = 1.0, cosine = std::clamp(static_cast<double>(seen), 0.0, 1.0);
    // A film no thickness is the air (a smooth step to the film's index over the first 0.03 nanometres).
    const double step = std::clamp(static_cast<double>(thickness) / 0.03, 0.0, 1.0), smooth = step * step * (3.0 - 2.0 * step);
    const double film = outside + (static_cast<double>(film_ior) - outside) * smooth;
    const double under_squared = 1.0 - square(outside / film) * (1.0 - cosine * cosine);
    if (under_squared < 0) return {1, 1, 1};  // all of it thrown back within the film
    const double under = math::det::sqrt(under_squared);
    const double first = schlick(square((film - outside) / (film + outside)), cosine), through = 1.0 - first;
    const double film_turn = film < outside ? math::det::pi : 0.0, back_turn = math::det::pi - film_turn;
    const double optical = 2.0 * film * static_cast<double>(thickness) * under;  // nanometres
    const std::array<double, 3> head{head_on.x, head_on.y, head_on.z};
    std::array<double, 3> out{};
    std::array<double, 3> base_index{}, second{}, turn{};
    for (int channel = 0; channel < 3; ++channel) {
        const double root = math::det::sqrt(std::clamp(head[static_cast<std::size_t>(channel)], 0.0, 0.9999));
        base_index[static_cast<std::size_t>(channel)] = (1.0 + root) / (1.0 - root);
        second[static_cast<std::size_t>(channel)] = schlick(square((base_index[static_cast<std::size_t>(channel)] - film) / (base_index[static_cast<std::size_t>(channel)] + film)), under);
        turn[static_cast<std::size_t>(channel)] = back_turn + (base_index[static_cast<std::size_t>(channel)] < film ? math::det::pi : 0.0);
    }
    // The eye's three colours' sensitivity to a path `difference` nanometres longer, turned by `shift`, as sRGB.
    const auto sensed = [](double difference, const std::array<double, 3>& shift) {
        const double phase = math::det::two_pi * difference * 1.0e-9;
        constexpr std::array<double, 3> value{5.4856e-13, 4.4201e-13, 5.2481e-13}, place{1.6810e+06, 1.7953e+06, 2.2084e+06}, spread{4.3278e+09, 9.3046e+09, 6.6121e+09};
        std::array<double, 3> xyz{};
        for (std::size_t channel = 0; channel < 3; ++channel)
            xyz[channel] = value[channel] * math::det::sqrt(math::det::two_pi * spread[channel]) * math::det::cos(place[channel] * phase + shift[channel]) * math::det::exp(-phase * phase * spread[channel]);
        xyz[0] += 9.7470e-14 * math::det::sqrt(math::det::two_pi * 4.5282e+09) * math::det::cos(2.2399e+06 * phase + shift[0]) * math::det::exp(-4.5282e+09 * phase * phase);
        for (double& one : xyz) one /= 1.0685e-7;
        return std::array<double, 3>{3.2404542 * xyz[0] - 1.5371385 * xyz[1] - 0.4985314 * xyz[2], -0.9692660 * xyz[0] + 1.8760108 * xyz[1] + 0.0415560 * xyz[2],
                                     0.0556434 * xyz[0] - 0.2040259 * xyz[1] + 1.0572252 * xyz[2]};
    };
    std::array<double, 3> compound{}, reflected_twice{}, order{};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        compound[channel] = std::clamp(first * second[channel], 1e-5, 0.9999);
        reflected_twice[channel] = square(through) * second[channel] / (1.0 - compound[channel]);
        out[channel] = first + reflected_twice[channel];
        order[channel] = reflected_twice[channel] - through;
    }
    for (int times = 1; times <= 2; ++times) {
        std::array<double, 3> shift{};
        for (std::size_t channel = 0; channel < 3; ++channel) order[channel] *= math::det::sqrt(compound[channel]), shift[channel] = static_cast<double>(times) * turn[channel];
        const std::array<double, 3> felt = sensed(static_cast<double>(times) * optical, shift);
        for (std::size_t channel = 0; channel < 3; ++channel) out[channel] += order[channel] * 2.0 * felt[channel];
    }
    return {static_cast<float>(std::max(out[0], 0.0)), static_cast<float>(std::max(out[1], 0.0)), static_cast<float>(std::max(out[2], 0.0))};
}
Vec3 mirrors_at(const Material& material, float glance5, float seen) noexcept {
    const Mirrors ends = mirrors_of(material);
    const Vec3 plain = ends.head_on + (Vec3{ends.edge, ends.edge, ends.edge} - ends.head_on) * glance5;
    const float iridescent = std::clamp(material.iridescence, 0.0f, 1.0f);
    if (!(iridescent > 0)) return plain;
    return plain + (film_mirrors(material.film_ior, material.film_thickness, seen, ends.head_on) - plain) * iridescent;
}
Vec3 reflected(const Material& material, Vec3 normal, Vec3 toward_eye, Vec3 toward_light, float facing) noexcept {
    const float rough = std::clamp(material.roughness, 0.04f, 1.0f), metal = std::clamp(material.metallic, 0.0f, 1.0f);
    // What goes on through the surface (`transmission`) is not scattered back.
    const Vec3 matt = material.base * ((1.0f - metal) * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f)) * facing);
    const float seen = math::dot(normal, toward_eye);
    if (!(seen > 0)) return matt;  // seen from behind (a smooth normal at a rim): nothing mirrored
    const Vec3 half = math::normalized(toward_eye + toward_light);
    const float along_half = std::max(math::dot(normal, half), 0.0f), eye_half = std::max(math::dot(toward_eye, half), 0.0f);
    // How many of the surface's small faces look along `half` (GGX; without the 1/π a matt surface here does
    // not have either).
    const float spread = rough * rough * rough * rough;
    const float under = along_half * along_half * (spread - 1.0f) + 1.0f;
    const float facets = spread / (under * under);
    // How much of them one hides from another, toward the light and toward the eye.
    const float k = (rough + 1.0f) * (rough + 1.0f) * 0.125f;
    const float unhidden = 1.0f / ((facing * (1.0f - k) + k) * (seen * (1.0f - k) + k));
    // How much is mirrored rather than taken in: more at a glancing look.
    const float glance = 1.0f - eye_half, glance5 = glance * glance * glance * glance * glance;
    const Vec3 mirrored = mirrors_at(material, glance5, seen);
    return matt + math::scaled(mirrored, kept(material, seen)) * (facets * unhidden * 0.25f * facing);
}
Vec3 reflected_drawn_out(const Material& material, Vec3 normal, Vec3 along, Vec3 toward_eye, Vec3 toward_light, float facing) noexcept {
    const float rough = std::clamp(material.roughness, 0.04f, 1.0f), metal = std::clamp(material.metallic, 0.0f, 1.0f);
    const Vec3 matt = material.base * ((1.0f - metal) * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f)) * facing);
    const float seen = math::dot(normal, toward_eye);
    if (!(seen > 0)) return matt;
    const float strength = std::clamp(material.anisotropy, 0.0f, 1.0f);
    const float alpha = rough * rough, along_alpha = alpha + (1.0f - alpha) * strength * strength, across_alpha = alpha;
    const Vec3 across = math::cross(normal, along);
    const Vec3 half = math::normalized(toward_eye + toward_light);
    const float half_along = math::dot(along, half) / along_alpha, half_across = math::dot(across, half) / across_alpha, half_up = math::dot(normal, half);
    const float spread = half_along * half_along + half_across * half_across + half_up * half_up;
    const float facets = 1.0f / (along_alpha * across_alpha * spread * spread);
    const auto reach = [&](Vec3 way, float up) {
        const float on_along = math::dot(along, way) * along_alpha, on_across = math::dot(across, way) * across_alpha;
        return std::sqrt(on_along * on_along + on_across * on_across + up * up);
    };
    const float visible = 0.5f / (facing * reach(toward_eye, seen) + seen * reach(toward_light, facing));
    const float eye_half = std::max(math::dot(toward_eye, half), 0.0f), glance = 1.0f - eye_half, glance5 = glance * glance * glance * glance * glance;
    const Vec3 mirrored = mirrors_at(material, glance5, seen);
    return matt + math::scaled(mirrored, kept(material, seen)) * (facets * visible * facing);
}
std::optional<Vec3> ball_shine(Vec3 radiance, bool physical, float radius, float apart, float edge, Vec3 arriving) noexcept {
    if (!(radius > 0)) return std::nullopt;
    if (math::dot(radiance, radiance) > 0) return radiance * edge;
    if (!physical) return std::nullopt;
    return arriving * (apart * apart / (radius * radius));
}
namespace {
// The sixteen fixed places of a square a ball of light is asked by: each one's first number, and its second as a
// turn about.
constexpr std::uint32_t ball_ways = 16;
struct BallWays {
    std::array<float, ball_ways> first{}, cos{}, sin{};
};
const BallWays& ways_of_ball() noexcept {
    static const BallWays made = [] {
        BallWays ways;
        for (std::uint32_t way = 0; way < ball_ways; ++way) {
            ways.first[way] = (static_cast<float>(way) + 0.5f) / static_cast<float>(ball_ways);
            const std::uint32_t turned = ((way & 1u) << 3) | ((way & 2u) << 1) | ((way & 4u) >> 1) | ((way & 8u) >> 3);  // Hammersley's: the bits about
            const double turn = math::det::two_pi * (static_cast<double>(turned) / static_cast<double>(ball_ways));
            ways.cos[way] = static_cast<float>(math::det::cos(turn)), ways.sin[way] = static_cast<float>(math::det::sin(turn));
        }
        return ways;
    }();
    return made;
}
}  // namespace
Vec3 of_ball(const Material& material, Vec3 normal, Vec3 drawn_out, Vec3 toward_eye, Vec3 to, float radius) noexcept {
    const float seen = math::dot(normal, toward_eye), apart = math::length(to);
    if (!(seen > 0) || !(apart > 0)) return {0, 0, 0};
    const float rough = std::clamp(material.roughness, 0.04f, 1.0f), metal = std::clamp(material.metallic, 0.0f, 1.0f);
    const bool drawn = material.anisotropy > 0 && math::dot(drawn_out, drawn_out) > 0;
    // The ball's size as an angle's sine, and the sky it takes over π: what a point's colour is to its radiance.
    const float size = std::min(radius / apart, 1.0f), cosine = std::sqrt(1.0f - size * size), solid = 2.0f * size * size / (1.0f + cosine);
    if (!(solid > 0)) return {0, 0, 0};
    const Vec3 middle = to * (1.0f / apart);
    // The highlight of one way, of a light of colour 1.
    const auto mirrored_from = [&](Vec3 way) -> Vec3 {
        const float facing = math::dot(normal, way);
        if (!(facing > 0)) return {0, 0, 0};
        const Vec3 matt = material.base * ((1.0f - metal) * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f)) * facing);
        return (drawn ? reflected_drawn_out(material, normal, drawn_out, toward_eye, way, facing) : reflected(material, normal, toward_eye, way, facing)) - matt;
    };
    // How wide the highlight's lobe is (drawn out: its two widths' mean), and how the ball's size stands to it.
    float spread = rough * rough;
    if (drawn) {
        const float strength = std::clamp(material.anisotropy, 0.0f, 1.0f);
        spread = std::sqrt(spread * (spread + (1.0f - spread) * strength * strength));
    }
    const float wide = size / spread;
    const auto eased = [](float from, float to_, float at) {
        const float share = std::clamp((at - from) / (to_ - from), 0.0f, 1.0f);
        return share * share * (3.0f - 2.0f * share);
    };
    // A ball small against the lobe is its middle; about the lobe's size, its ways evenly; larger, those and as many
    // more where the surface's small faces throw the eye's way, each weighed by how likely either was (Veach).
    const float by_ball = eased(0.25f, 0.5f, wide), by_both = eased(1.0f, 2.0f, wide);
    Vec3 out{0, 0, 0};
    if (by_ball < 1) out = mirrored_from(middle) * (solid * (1.0f - by_ball));
    if (by_ball > 0) {
        const BallWays& ways = ways_of_ball();
        const float share = spread * spread;
        const auto likely = [&](Vec3 way) {  // π × how likely the lobe was to throw the eye's way there
            const float up = std::max(math::dot(normal, math::normalized(toward_eye + way)), 0.0f), under = up * up * (share - 1.0f) + 1.0f;
            const float alone = 2.0f * seen / (seen + std::sqrt(share + (1.0f - share) * seen * seen));
            return alone * (share / (under * under)) / (4.0f * seen);
        };
        const Vec3 aside = math::normalized(math::cross(std::abs(middle.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, middle)), other = math::cross(middle, aside);
        Vec3 evenly{0, 0, 0}, both{0, 0, 0};
        for (std::uint32_t way = 0; way < ball_ways; ++way) {
            const float along = 1.0f - ways.first[way] * (1.0f - cosine), off = std::sqrt(std::max(0.0f, 1.0f - along * along));
            const Vec3 toward = aside * (off * ways.cos[way]) + other * (off * ways.sin[way]) + middle * along;
            const Vec3 sent = mirrored_from(toward);
            evenly = evenly + sent;
            if (by_both > 0) both = both + sent * (1.0f / (likely(toward) + 1.0f / solid));
        }
        if (by_both > 0) {
            // The small faces the eye sees (Heitz, 2018), in the frame of the normal.
            const Vec3 across = math::normalized(math::cross(std::abs(normal.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, normal)), upward = math::cross(normal, across);
            const Vec3 eye_here{math::dot(toward_eye, across), math::dot(toward_eye, upward), seen};
            const Vec3 stretched = math::normalized(Vec3{eye_here.x * spread, eye_here.y * spread, eye_here.z});
            const float level = stretched.x * stretched.x + stretched.y * stretched.y;
            const Vec3 one = level > 1e-12f ? Vec3{-stretched.y, stretched.x, 0} * (1.0f / std::sqrt(level)) : Vec3{1, 0, 0}, two = math::cross(stretched, one);
            for (std::uint32_t way = 0; way < ball_ways; ++way) {
                const float far = std::sqrt(ways.first[way]), side = far * ways.cos[way], lean = 0.5f * (1.0f + stretched.z);
                const float rise = (1.0f - lean) * std::sqrt(std::max(0.0f, 1.0f - side * side)) + lean * far * ways.sin[way];
                const Vec3 on = one * side + two * rise + stretched * std::sqrt(std::max(0.0f, 1.0f - side * side - rise * rise));
                const Vec3 small = math::normalized(Vec3{on.x * spread, on.y * spread, std::max(on.z, 1e-6f)});
                const Vec3 leaves = small * (2.0f * math::dot(eye_here, small)) - eye_here;
                const Vec3 toward = across * leaves.x + upward * leaves.y + normal * leaves.z;
                if (math::dot(toward, middle) >= cosine) both = both + mirrored_from(toward) * (1.0f / (likely(toward) + 1.0f / solid));
            }
        }
        const float mean = 1.0f / static_cast<float>(ball_ways);
        out = out + evenly * (mean * solid * by_ball * (1.0f - by_both)) + both * (mean * by_both);
    }
    // No more than the surface mirrors of anything at this look.
    const float glance = 1.0f - std::min(seen, 1.0f), glance5 = glance * glance * glance * glance * glance;
    const Vec3 most = math::scaled(mirrors_at(material, glance5, seen), kept(material, seen));
    return {std::clamp(out.x, 0.0f, most.x), std::clamp(out.y, 0.0f, most.y), std::clamp(out.z, 0.0f, most.z)};
}
Vec3 drawn_out_normal(const Material& material, Vec3 normal, Vec3 along, Vec3 toward_eye) noexcept {
    const float rough = std::clamp(material.roughness, 0.04f, 1.0f), strength = std::clamp(material.anisotropy, 0.0f, 1.0f);
    const Vec3 across_eye = math::cross(along, toward_eye), toward = math::cross(across_eye, along);
    const float bend = 1.0f - strength * (1.0f - rough), bend4 = bend * bend * bend * bend;
    const Vec3 bent = toward + (normal - toward) * bend4;
    return math::dot(bent, bent) > 0 ? math::normalized(bent) : normal;
}
namespace {
// The `which`th of `count` fixed ways' two numbers (Hammersley's): (which + ½) / count, and which's bits turned about.
std::pair<double, double> hammersley(int which, int count) noexcept {
    std::uint32_t bits = static_cast<std::uint32_t>(which);
    bits = (bits << 16) | (bits >> 16), bits = ((bits & 0x55555555u) << 1) | ((bits & 0xAAAAAAAAu) >> 1), bits = ((bits & 0x33333333u) << 2) | ((bits & 0xCCCCCCCCu) >> 2);
    bits = ((bits & 0x0F0F0F0Fu) << 4) | ((bits & 0xF0F0F0F0u) >> 4), bits = ((bits & 0x00FF00FFu) << 8) | ((bits & 0xFF00FF00u) >> 8);
    return {(static_cast<double>(which) + 0.5) / count, static_cast<double>(bits) * (1.0 / 4294967296.0)};
}
// The roughness whose spread covers `stands_for` of all ways (its α² that over π).
float covering(float stands_for) noexcept { return std::clamp(std::sqrt(std::sqrt(stands_for / 3.14159265f)), 0.0f, 1.0f); }
}  // namespace

Vec3 sheen_about(const Surroundings& picture, float roughness, Vec3 normal, Vec3 toward_eye) noexcept {
    constexpr int ways = 32;
    const Vec3 aside = math::normalized(math::cross(std::abs(normal.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, normal)), other = math::cross(normal, aside);
    Vec3 sum{0, 0, 0};
    for (int which = 0; which < ways; ++which) {
        const auto [first, turn] = hammersley(which, ways);
        const double out = math::det::sqrt(first), around = turn * math::det::two_pi;
        const float up = static_cast<float>(math::det::sqrt(1.0 - first));
        const Vec3 way = math::normalized(aside * static_cast<float>(out * math::det::cos(around)) + other * static_cast<float>(out * math::det::sin(around)) + normal * up);
        if (!(up > 0)) continue;
        // How likely: facing ÷ π; the lobe's measure is the pass's (π in), so over it the facing alone is left.
        const float likelihood = up / 3.14159265f;
        sum = sum + picture.blurred(way, covering(1.0f / (static_cast<float>(ways) * likelihood))) * (sheen_reflected(roughness, normal, toward_eye, way, up) / up);
    }
    return sum * (1.0f / ways);
}

Vec3 mirrored_drawn_out(const Material& material, const Environment& environment, Vec3 normal, Vec3 along, Vec3 toward_eye) noexcept {
    const float seen = math::dot(normal, toward_eye);
    if (!environment.picture || !(seen > 0)) return mirrored(material, environment, drawn_out_normal(material, normal, along, toward_eye), toward_eye);
    const float rough = std::clamp(material.roughness, 0.04f, 1.0f), strength = std::clamp(material.anisotropy, 0.0f, 1.0f);
    const float alpha = rough * rough, along_alpha = alpha + (1.0f - alpha) * strength * strength, across_alpha = alpha;
    const Vec3 across = math::cross(normal, along);
    const auto reach = [&](Vec3 way, float up) {
        const float on_along = math::dot(along, way) * along_alpha, on_across = math::dot(across, way) * across_alpha;
        return std::sqrt(on_along * on_along + on_across * on_across + up * up);
    };
    constexpr int ways = 64;
    Vec3 sum{0, 0, 0};
    for (int which = 0; which < ways; ++which) {
        const auto [first, share_of_turn] = hammersley(which, ways);
        const double turn = share_of_turn * math::det::two_pi;
        // A small face's slope, of a spread of 1, stretched by the lobe's own along and across.
        const double slope = math::det::sqrt(first / (1.0 - first));
        const float slope_along = static_cast<float>(slope * math::det::cos(turn)) * along_alpha, slope_across = static_cast<float>(slope * math::det::sin(turn)) * across_alpha;
        const Vec3 half = math::normalized(normal - along * slope_along - across * slope_across);
        const float eye_half = math::dot(toward_eye, half), up = math::dot(normal, half);
        if (!(eye_half > 0) || !(up > 0)) continue;
        const Vec3 way = half * (2.0f * eye_half) - toward_eye;
        const float facing = math::dot(normal, way);
        if (!(facing > 0)) continue;
        // What the lobe throws over how likely the way was: the faces' count cancels, leaving how much of them is
        // seen (height-correlated) and what they mirror.
        const float visible = 0.5f / (facing * reach(toward_eye, seen) + seen * reach(way, facing));
        const float glance = 1.0f - eye_half, glance5 = glance * glance * glance * glance * glance;
        const float weight = visible * facing * 4.0f * eye_half / up;
        // Read as blurred as the share of all ways this one stands for (one over their count times how likely it
        // was): the roughness whose spread covers that much (its α² that over π). The lobe's own spread is in the
        // ways chosen, so it is not read in again.
        const float on_along = math::dot(along, half) / along_alpha, on_across = math::dot(across, half) / across_alpha;
        const float stretched = on_along * on_along + on_across * on_across + up * up;
        const float likelihood = up / (3.14159265f * along_alpha * across_alpha * stretched * stretched * 4.0f * eye_half);
        const float read_rough = covering(1.0f / (static_cast<float>(ways) * likelihood));
        sum = sum + math::scaled(mirrors_at(material, glance5, seen), environment.picture->blurred(way, read_rough)) * weight;
    }
    return math::scaled(sum * (1.0f / ways), kept(material, seen));
}
Vec3 mirrored(const Material& material, const Environment& environment, Vec3 normal, Vec3 toward_eye) noexcept {
    const float rough = std::clamp(material.roughness, 0.04f, 1.0f), metal = std::clamp(material.metallic, 0.0f, 1.0f);
    const float seen = std::max(math::dot(normal, toward_eye), 0.0f);
    const Vec3 way = normal * (2.0f * seen) - toward_eye;  // the eye's way, turned about the normal
    const float size = math::length(way);
    if (environment.picture) {
        const Mirrors ends = mirrors_of(material);
        const Vec2 share = environment.picture->share(seen, rough);
        // A rough surface's highlight is not about the eye's way turned over: its small faces lean it toward
        // the normal — by the highlight's own spread (the roughness to the fourth: nothing to speak of below
        // 0.3, wholly at the roughest), the lean that is nearest the light followed along rays at every
        // roughness tried (README: the lean, measured).
        const float spread = rough * rough, toward_way = 1.0f - spread * spread;
        const Vec3 turned = size > 0 ? way * (1.0f / size) : normal;
        const Vec3 leaned = normal + (turned - normal) * toward_way;
        const float leaned_size = math::length(leaned);
        Vec3 shared = ends.head_on * share.x + Vec3{share.y * ends.edge, share.y * ends.edge, share.y * ends.edge};
        // A film: what it mirrors at this look in place of Schlick's, over the share of an even light.
        if (material.iridescence > 0)
            shared = shared + (film_mirrors(material.film_ior, material.film_thickness, seen, ends.head_on) * (share.x + share.y) - shared) * std::clamp(material.iridescence, 0.0f, 1.0f);
        return math::scaled(math::scaled(shared, kept(material, seen)), environment.picture->blurred(leaned_size > 0 ? leaned * (1.0f / leaned_size) : normal, rough));
    }
    const Vec3 there = environment.toward(size > 0 ? way * (1.0f / size) : normal);
    const Vec3 blurred = there + (environment.level - there) * rough;
    const float glance = 1.0f - seen, glance5 = glance * glance * glance * glance * glance;
    const Mirrors ends = mirrors_of(material);
    // A rough surface mirrors less of a glancing look than a smooth one does.
    const Vec3 share = mirrors_at(material, glance5 * (1.0f - rough), seen);
    return math::scaled(share, blurred);
}
Vec3 reflected_ambient(const Material& material) noexcept {
    const float metal = std::clamp(material.metallic, 0.0f, 1.0f);
    return material.base * ((1.0f - metal) * (1.0f - std::clamp(material.transmission, 0.0f, 1.0f))) + mirrors_of(material).head_on;
}

float through(const Fog& fog, Vec3 eye, Vec3 toward, float length) noexcept {
    if (!(fog.density > 0) || !(length > 0)) return 1;
    if (fog.clear > 0) {
        if (!(length > fog.clear)) return 1;
        eye = eye + toward * fog.clear, length -= fog.clear;  // (an endless ray stays endless)
    }
    // The density where the eye is; and how fast it thins along the ray (a unit of length).
    const double here = static_cast<double>(fog.density) * (fog.falloff > 0 ? math::det::exp(std::clamp(-static_cast<double>(fog.falloff) * (eye.y - fog.base), -60.0, 60.0)) : 1.0);
    const double thins = static_cast<double>(fog.falloff) * toward.y;
    const bool endless = !(length < std::numeric_limits<float>::max());
    double depth = 0;  // ∫ density along the ray: here · (1 − e^(−thins · length)) / thins
    if (endless) {
        if (!(thins > 1e-9)) return 0;  // level or downward for ever: nothing comes through
        depth = here / thins;
    } else if (std::abs(thins * length) < 1e-5) {
        depth = here * length;
    } else {
        depth = here * (1.0 - math::det::exp(std::clamp(-thins * length, -60.0, 60.0))) / thins;
    }
    return depth > 60 ? 0.0f : static_cast<float>(math::det::exp(-depth));
}

namespace {

// Whether a surface that cuts itself out is there where a ray met triangle `corner` of `mesh`, `distance` along:
// its opacity, by the mesh's colour and its picture's cover at the place, against the cut.
bool there(const geom::Ray& ray, const geom::Mesh& mesh, const std::array<std::uint32_t, 3>& corner, float distance, const Material& material, const Texture* cover) noexcept {
    float hides = material.opacity;
    const std::vector<Vec2>& uvs = material.placing.base.set ? mesh.second_uvs : mesh.uvs;
    const bool pictured = cover && corner[0] < uvs.size() && corner[1] < uvs.size() && corner[2] < uvs.size();
    const bool coloured = corner[0] < mesh.colours.size() && corner[1] < mesh.colours.size() && corner[2] < mesh.colours.size();
    if (pictured || coloured) {
        // Where on the triangle: each corner's share is the area across from it.
        const Vec3 first = mesh.positions[corner[0]], second = mesh.positions[corner[1]], third = mesh.positions[corner[2]];
        const Vec3 met = ray.from + ray.along * distance, face = math::cross(second - first, third - first);
        const float whole = math::dot(face, face);
        if (whole > 0) {
            const float share_second = math::dot(math::cross(met - first, third - first), face) / whole, share_third = math::dot(math::cross(second - first, met - first), face) / whole;
            const float share_first = 1 - share_second - share_third;
            if (coloured) hides *= mesh.colours[corner[0]].w * share_first + mesh.colours[corner[1]].w * share_second + mesh.colours[corner[2]].w * share_third;
            if (pictured)
                hides *= cover->cover_at(material.placing.base.of({uvs[corner[0]].x * share_first + uvs[corner[1]].x * share_second + uvs[corner[2]].x * share_third,
                                                                   uvs[corner[0]].y * share_first + uvs[corner[1]].y * share_second + uvs[corner[2]].y * share_third}));
        }
    }
    return !(hides < material.cutout);
}
const Texture* cover_of(const Material& material, const Texture* picture, const geom::Mesh& mesh) noexcept {
    return material.cutout > 0 && picture && !picture->cover.empty() && !(material.placing.base.set ? mesh.second_uvs : mesh.uvs).empty() ? picture : nullptr;
}
// How far along the ray a cut-out surface's triangle is met where it is there, or nothing.
[[nodiscard]] auto cut_triangle(const geom::Ray& ray, const geom::Mesh& mesh, const Material& material, const Texture* picture) noexcept {
    return [&ray, &mesh, &material, cover = cover_of(material, picture, mesh)](std::uint32_t triangle) -> std::optional<float> {
        const std::size_t at = static_cast<std::size_t>(triangle) * 3;
        if (at + 2 >= mesh.indices.size()) return std::nullopt;
        const std::array<std::uint32_t, 3> corner{mesh.indices[at], mesh.indices[at + 1], mesh.indices[at + 2]};
        if (corner[0] >= mesh.positions.size() || corner[1] >= mesh.positions.size() || corner[2] >= mesh.positions.size()) return std::nullopt;
        const std::optional<float> distance = geom::meet(ray, mesh.positions[corner[0]], mesh.positions[corner[1]], mesh.positions[corner[2]]);
        return distance && there(ray, mesh, corner, *distance, material, cover) ? distance : std::nullopt;
    };
}
bool blocks(const geom::Ray& ray, const geom::Mesh& mesh, const geom::Bvh& tree, const Material* material, const Texture* picture, float farthest) noexcept {
    if (!material || !(material->cutout > 0)) return geom::blocked(ray, mesh, tree, farthest);
    return geom::blocked(tree, ray, cut_triangle(ray, mesh, *material, picture), farthest);
}

}  // namespace

std::optional<geom::RayHit> meet(const geom::Ray& ray, const geom::Mesh& mesh, const geom::Bvh& tree, const Material* material, const Texture* picture, float farthest) {
    if (!material || !(material->cutout > 0)) return geom::meet(ray, mesh, tree, farthest);
    return geom::nearest(tree, ray, cut_triangle(ray, mesh, *material, picture), farthest);
}

struct Pass::Rows {
    std::vector<Drawing>             drawings;
    std::vector<std::vector<Binned>> bins;       // a band's each, its triangles in the draws' order
    std::vector<Stats>               counted;    // a band's counts of its pixels
    std::vector<std::vector<Laid>>   seen_over;  // a band's samples of surfaces seen through
};

void Pass::draw(const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, const Assets& assets, Targets& out, const Options& options) {
    last_ = {};
    out.draws.assign(extracted.draws.begin(), extracted.draws.end());
    const std::size_t pixels = static_cast<std::size_t>(out.width) * out.height;
    if (out.depth.size() != pixels) out.resize(out.width, out.height);
    const float empty_depth = options.reversed_depth ? 0.0f : 1.0f;  // nothing drawn there
    std::ranges::fill(out.depth, empty_depth);
    std::ranges::fill(out.normal, Vec3{}), std::ranges::fill(out.velocity, Vec2{0, 0}), std::ranges::fill(out.ids, Pixel{}), std::ranges::fill(out.light, options.background);
    out.through.clear(), laid_.clear();
    std::ranges::fill(out.clear, options.environment.on && options.environment.behind && options.environment.picture ? 0.0f : 1.0f);
    const std::array<std::uint8_t, 4> clear{encoded(options.background.x), encoded(options.background.y), encoded(options.background.z), 255};
    for (std::size_t pixel = 0; pixel < pixels; ++pixel) std::copy_n(clear.begin(), 4, out.colour.begin() + static_cast<std::ptrdiff_t>(pixel * 4));

    const Mat4 clip = view.projection * view.view;
    const geom::Frustum frustum = geom::Frustum::of(clip);
    const std::optional<Mat4> camera = math::inverse(view.view);
    const std::span<const scene::Instance> instances = scene.instances();

    std::array<Lamp, most_lamps> lamps{};
    std::size_t lamp_count = 0;
    for (const std::uint32_t index : extracted.lights) {
        if (lamp_count == lamps.size() || index >= scene.lights().size()) break;
        const scene::Light& light = scene.lights()[index];
        const LampShape shape = lamp_shape(light);
        Lamp& lamp = lamps[lamp_count] = {light.kind, shape.colour, light.at, math::normalized(light.toward), std::max(light.range, 1e-6f), shape.cone_cosine, shape.physical, shape.inner_cosine, light.highlight};
        if (light.radius > 0 && light.kind != scene::LightKind::sun) {
            const std::uint64_t turned = math::mix64(options.lamp_seed) + 2 * lamp_count;
            lamp.radius = light.radius, lamp.radiance = light.radiance;
            lamp.draw = {static_cast<float>(math::unit24(math::mix64(turned))), static_cast<float>(math::unit24(math::mix64(turned + 1)))};
        }
        ++lamp_count;
    }
    // What can cast a shadow: every instance of the scene with a tree, seen by this view or not.
    casters_.clear();
    if ((options.shadows || options.reflection_rays > 0 || options.occlusion_rays > 0) && !assets.trees.empty())
        for (const scene::Instance& instance : instances) {
            if (instance.hidden || !instance.casts || instance.mesh >= assets.meshes.size() || instance.mesh >= assets.trees.size() || !assets.meshes[instance.mesh] || !assets.trees[instance.mesh]) continue;
            const Material* material = instance.material < assets.materials.size() ? &assets.materials[instance.material] : nullptr;
            if (material && material->see_through) continue;  // it hides nothing from a light
            const std::optional<Mat4> back = math::inverse(instance.world);
            if (!back) continue;
            const Texture* picture = material && material->texture < assets.textures.size() ? assets.textures[material->texture] : nullptr;
            casters_.push_back({*back, geom::moved(instance.world, instance.bounds), &assets.meshes[instance.mesh]->mesh, assets.trees[instance.mesh], material, picture, instance.world});
        }
    // Rows are shared among threads in bands: whatever is of a pixel is its band's, in the draws' order.
    const std::size_t bands = (static_cast<std::size_t>(std::max(out.height, 0)) + band_rows - 1) / band_rows;
    if (!rows_ || rows_.use_count() > 1) rows_ = std::make_shared<Rows>();
    std::vector<Drawing>& drawings = rows_->drawings;
    std::vector<std::vector<Binned>>& bins = rows_->bins;
    std::vector<Stats>& counted = rows_->counted;
    std::vector<std::vector<Laid>>& seen_over = rows_->seen_over;
    bins.resize(bands), seen_over.resize(bands);
    counted.assign(bands, Stats{});
    for (std::vector<Laid>& of_band : seen_over) of_band.clear();
    // The jitter: every corner moved by so much of a pixel — in clip space, by so much of its own w.
    Mat4 aside;
    if (out.width > 0 && out.height > 0) aside.at(3, 0) = 2.0f * options.jitter.x / static_cast<float>(out.width), aside.at(3, 1) = -2.0f * options.jitter.y / static_cast<float>(out.height);
    // Applied to each corner after the clipping (`aside * clip`: the column that multiplies the corner's own w).
    Raster raster{out, options, &last_, std::span(lamps).first(lamp_count), casters_, {}, {}, true, aside};
    raster.fog = options.fog.density > 0 && camera.has_value();
    if (camera) raster.eye = math::point(*camera, {0, 0, 0});
    if (options.samples >= 4) {
        looks_.depth.assign(pixels, {empty_depth, empty_depth, empty_depth, empty_depth});
        looks_.met.assign(pixels, 0);
        looks_.apart.resize(bands);
        for (std::vector<Looks::Apart>& of_band : looks_.apart) of_band.clear();
        raster.looks = &looks_;
    }

    // Everything whole first; then what lets light through, over the light of what is behind it; then the surfaces
    // seen through, their samples kept to be laid over it.
    raster.clip = clip, raster.behind = nullptr;
    const auto stage_of = [](const Material& material) { return material.see_through ? 2 : material.transmission > 0 ? 1 : 0; };
    // The background at a pixel: the frame's own, or through the fog a surface infinitely far along the pixel's ray — the
    // picture of the surroundings there, where that is what is behind.
    const bool pictured = pictured_behind(options);
    const std::optional<Mat4> back_from = raster.fog || pictured ? math::inverse(clip) : std::nullopt;
    const bool varies = back_from || options.edges;  // else one colour, which the picture was filled with
    // Whether the background goes through the fog itself: not where surfaces fade into it.
    const bool fogs_behind = raster.fog && !options.fog.into_background;
    const float open = pictured ? 0.0f : 1.0f;  // how much of the background shows where nothing is drawn (`Targets::clear`)
    const auto background_at = [&](int column, int row) {
        if (!back_from) return backdrop(options, column, row, out.width, out.height);
        const Vec3 through_pixel = math::point(*back_from, {(static_cast<float>(column) + 0.5f) / static_cast<float>(out.width) * 2 - 1, 1 - (static_cast<float>(row) + 0.5f) / static_cast<float>(out.height) * 2, 0.5f});
        const Vec3 to = through_pixel - raster.eye;
        const float apart = math::length(to);
        if (!(apart > 0)) return backdrop(options, column, row, out.width, out.height);
        const Vec3 way = to * (1.0f / apart);
        const Vec3 far = pictured ? options.environment.picture->toward(way) : backdrop(options, column, row, out.width, out.height);
        const float share = fogs_behind ? through(options.fog, raster.eye, way, std::numeric_limits<float>::infinity()) : 1.0f;
        return fogs_behind ? options.fog.colour + (far - options.fog.colour) * share : far;
    };
    // What is drawn so far as a picture: the background where nothing is, and of a pixel's four places the mean — of the
    // colours as the display takes them for the colour, to the nearest, as a device's own mean of four.
    const auto shown_so_far = [&](bool first_time) {
        in_parallel(bands, options.workers, [&](std::size_t band) {
        std::uint64_t& fogged = counted[band].fogged;
        for (int row = static_cast<int>(band) * band_rows; row < std::min(out.height, (static_cast<int>(band) + 1) * band_rows); ++row)
            for (int column = 0; column < out.width; ++column) {
                const std::size_t pixel = static_cast<std::size_t>(row) * out.width + column;
                const auto put = [&](std::size_t channel, int level) { out.colour[pixel * 4 + channel] = static_cast<std::uint8_t>(level); };
                if (!raster.looks) {
                    if (!varies || out.ids[pixel].draw != none || !first_time) continue;
                    const Vec3 colour = background_at(column, row);
                    out.light[pixel] = colour;
                    put(0, encoded(colour.x)), put(1, encoded(colour.y)), put(2, encoded(colour.z));
                    if (fogs_behind) ++fogged;
                    continue;
                }
                const std::array<float, 4>& depth = looks_.depth[pixel];
                if (looks_.met[pixel] == 0) {  // one light for all of it, or nothing
                    if (depth[0] == empty_depth) {
                        if (!varies) continue;
                        out.light[pixel] = background_at(column, row);
                        fogged += fogs_behind && first_time;
                    }
                    const Vec3 colour = out.light[pixel];
                    put(0, encoded(colour.x)), put(1, encoded(colour.y)), put(2, encoded(colour.z));
                    continue;
                }
                const Looks::Apart& apart = looks_.apart[band][looks_.met[pixel] - 1];
                Vec3 light{}, behind{};
                float clear = 0;
                std::array<int, 3> level{};
                bool worked_out = false;
                for (std::size_t place = 0; place < 4; ++place) {
                    const bool drawn = depth[place] != empty_depth;
                    if (!drawn && !worked_out) behind = background_at(column, row), worked_out = true, fogged += fogs_behind && first_time;
                    const Vec3 colour = drawn ? apart.light[place] : behind;
                    light = light + colour * 0.25f, clear += (drawn ? apart.clear[place] : open) * 0.25f;
                    level[0] += encoded(colour.x), level[1] += encoded(colour.y), level[2] += encoded(colour.z);
                }
                out.light[pixel] = light, out.clear[pixel] = clear;
                for (std::size_t channel = 0; channel < 3; ++channel) put(channel, (level[channel] + 2) / 4);
            }
        });
    };

    // The triangle whose indices begin at `first`, its corners as the pass carries them: how many it has once held to the
    // view (0: wholly beyond one side of it, or nothing of it left), and whether it crossed the view's edge.
    struct Assembled {
        int  count = 0;
        bool beyond = false, clipped = false;
    };
    const auto assemble = [](const Drawing& drawing, std::size_t first, Polygon& polygon) {
        const geom::Mesh& mesh = *drawing.mesh;
        const geom::Mesh* was = drawing.was;
        std::array<Vec3, 3> at{};
        for (int corner = 0; corner < 3; ++corner) {
            const std::uint32_t vertex = mesh.indices[first + static_cast<std::size_t>(corner)];
            at[corner] = vertex < mesh.positions.size() ? mesh.positions[vertex] : Vec3{};
            polygon[corner] = {moved(drawing.to_clip, at[corner]), moved(drawing.before, was && vertex < was->positions.size() ? was->positions[vertex] : at[corner]),
                               vertex < mesh.normals.size() ? math::direction(drawing.for_normals, mesh.normals[vertex]) : Vec3{}, math::point(drawing.world, at[corner]),
                               {vertex < mesh.uvs.size() ? mesh.uvs[vertex].x : 0.0f, vertex < mesh.uvs.size() ? mesh.uvs[vertex].y : 0.0f,
                                vertex < mesh.second_uvs.size() ? mesh.second_uvs[vertex].x : 0.0f, vertex < mesh.second_uvs.size() ? mesh.second_uvs[vertex].y : 0.0f},
                               {}, vertex < mesh.colours.size() ? mesh.colours[vertex] : Vec4{1, 1, 1, 1}};
            if (drawing.raster.normal_picture && vertex < mesh.tangents.size()) {
                const Vec3 along = math::direction(drawing.world, {mesh.tangents[vertex].x, mesh.tangents[vertex].y, mesh.tangents[vertex].z});
                polygon[corner].tangent = {along.x, along.y, along.z, mesh.tangents[vertex].w};
            }
        }
        if (mesh.normals.empty()) {
            const Vec3 face = math::direction(drawing.for_normals, math::cross(at[1] - at[0], at[2] - at[0]));
            polygon[0].normal = polygon[1].normal = polygon[2].normal = face;
        }
        // Wholly beyond one side of the view: nothing of it is in the frame.
        bool beyond = false, crossing = false;
        for (int side = 0; side < planes; ++side) {
            const std::array<bool, 3> out_of{within(polygon[0].clip, side) < 0, within(polygon[1].clip, side) < 0, within(polygon[2].clip, side) < 0};
            beyond = beyond || (out_of[0] && out_of[1] && out_of[2]);
            const std::array<bool, 3> past{inside(polygon[0].clip, side) < 0, inside(polygon[1].clip, side) < 0, inside(polygon[2].clip, side) < 0};
            crossing = crossing || past[0] || past[1] || past[2];
        }
        if (beyond) return Assembled{.beyond = true};
        return Assembled{.count = crossing ? clipped(polygon, 3) : 3, .clipped = crossing};
    };
    for (const int stage : {0, 1, 2}) {
    // What is whole is drawn: the background behind it now, so that what lets light through sees it.
    if (stage == 1) shown_so_far(true);
    if (stage == 2 && raster.looks && raster.behind) shown_so_far(false);  // with what lets light through
    drawings.clear();
    for (std::vector<Binned>& bin : bins) bin.clear();
    for (std::uint32_t number = 0; number < extracted.draws.size() && pixels; ++number) {
        const scene::Draw& draw = extracted.draws[number];
        if (draw.instance >= instances.size() || draw.mesh >= assets.meshes.size() || !assets.meshes[draw.mesh] || draw.material >= assets.materials.size()) {
            if (stage == 0) ++last_.missing;
            continue;
        }
        if (stage_of(assets.materials[draw.material]) != stage) continue;
        const bool seen_through = stage == 2;
        // The light of what is whole, at every size, once: what a surface that lets light through shows behind it.
        if (stage == 1 && !raster.behind) {
            there_.resize(out.ids.size());
            for (std::size_t pixel = 0; pixel < out.ids.size(); ++pixel) there_[pixel] = 1.0f - out.clear[pixel];
            behind_ = Texture::of_light(out.light, there_, out.width, out.height).value_or(Texture{});
            raster.behind = &behind_;
            // What light leaving a solid can meet: every whole instance with a tree.
            whole_.clear();
            for (const scene::Instance& thing : instances) {
                if (thing.hidden || thing.mesh >= assets.meshes.size() || thing.mesh >= assets.trees.size() || !assets.meshes[thing.mesh] || !assets.trees[thing.mesh]) continue;
                const Material* made_of = thing.material < assets.materials.size() ? &assets.materials[thing.material] : nullptr;
                if (made_of && stage_of(*made_of) != 0) continue;
                const std::optional<Mat4> into = math::inverse(thing.world);
                if (!into) continue;
                const Texture* cover = made_of && made_of->texture < assets.textures.size() ? assets.textures[made_of->texture] : nullptr;
                whole_.push_back({*into, geom::moved(thing.world, thing.bounds), &assets.meshes[thing.mesh]->mesh, assets.trees[thing.mesh], made_of, cover, thing.world});
            }
            raster.whole = whole_;
        }
        ++last_.draws;
        const scene::Instance& instance = instances[draw.instance];
        const geom::ClusteredMesh& clustered = *assets.meshes[draw.mesh];
        const geom::Mesh& mesh = clustered.mesh;
        raster.material = assets.materials[draw.material];
        raster.base = raster.material.base;
        raster.own = raster.material, raster.shaded = 1;
        raster.turned_over = mirrors(instance.world);
        // A picture is drawn where the mesh has the texture coordinates it is laid by.
        const auto picture = [&](std::uint32_t which, const Placing& placing) {
            return (which < assets.textures.size() && !(placing.set ? mesh.second_uvs : mesh.uvs).empty()) ? assets.textures[which] : nullptr;
        };
        const Placings& placing = raster.material.placing;
        raster.texture = picture(raster.material.texture, placing.base), raster.surface = picture(raster.material.surface, placing.surface), raster.normal_picture = picture(raster.material.normal, placing.normal);
        raster.glow = picture(raster.material.glow, placing.glow), raster.shade = picture(raster.material.shade, placing.shade);
        raster.clearness = picture(raster.material.clearness, placing.clearness), raster.thick = picture(raster.material.thick, placing.thick);
        raster.coat = picture(raster.material.coat, placing.coat), raster.coat_rough = picture(raster.material.coat_rough, placing.coat_rough);
        raster.coat_normal_picture = picture(raster.material.coat_normal, placing.coat_normal), raster.sheen_picture = picture(raster.material.sheen_picture, placing.sheen);
        raster.anisotropy_picture = picture(raster.material.anisotropy_picture, placing.anisotropy);
        raster.film = picture(raster.material.film, placing.film), raster.film_thick = picture(raster.material.film_thick, placing.film_thick);
        raster.coloured = !mesh.colours.empty();
        raster.world = instance.world, raster.back = math::inverse(instance.world).value_or(Mat4{});
        raster.inside = &mesh, raster.inside_tree = draw.mesh < assets.trees.size() ? assets.trees[draw.mesh] : nullptr;
        const Mat4 to_clip = clip * instance.world;
        // Where it was a frame ago: its own place then, through the view then. New this frame: where it is.
        Mat4 before = to_clip;
        if (remembered_) {
            const auto found = std::ranges::lower_bound(before_ids_, instance.id);
            before = before_clip_ * (found != before_ids_.end() && *found == instance.id ? before_world_[static_cast<std::size_t>(found - before_ids_.begin())] : instance.world);
        }
        // A mesh bent since: each corner from where it was bent then (the same corners in the same order).
        const geom::Mesh* was = remembered_ && draw.mesh < assets.before.size() && assets.before[draw.mesh] ? &assets.before[draw.mesh]->mesh : nullptr;
        if (was && was->positions.size() != mesh.positions.size()) was = nullptr;
        raster.still = before.values == to_clip.values && !was;
        // Normals go by the inverse transposed; a world that cannot be inverted has no surface to light.
        const std::optional<Mat4> back = math::inverse(instance.world);
        const Mat4 for_normals = back ? math::transposed(*back) : instance.world;
        const std::array<float, 3> stretch{math::length(math::direction(instance.world, {1, 0, 0})), math::length(math::direction(instance.world, {0, 1, 0})),
                                           math::length(math::direction(instance.world, {0, 0, 1}))};
        const float largest = std::max({stretch[0], stretch[1], stretch[2]}), smallest = std::min({stretch[0], stretch[1], stretch[2]});
        // A cluster's cone is a cone still only where the instance is stretched the same every way.
        const bool even = back && camera && largest - smallest <= largest * 1e-4f;
        const Vec3 eye = even ? math::point(*back, math::point(*camera, {0, 0, 0})) : Vec3{};

        const std::uint32_t drawing_number = static_cast<std::uint32_t>(drawings.size());
        drawings.push_back({raster, number, &mesh, was, instance.world, to_clip, before, for_normals});
        Drawing& drawing = drawings.back();
        drawing.raster.laid = nullptr;
        for (std::uint32_t cluster_number = 0; cluster_number < clustered.clusters.size(); ++cluster_number) {
            const geom::Cluster& cluster = clustered.clusters[cluster_number];
            ++last_.clusters;
            if (options.cull_clusters) {
                if (!frustum.holds(geom::Sphere{math::point(instance.world, cluster.bounds.centre), cluster.bounds.radius * largest})) {
                    ++last_.clusters_outside;
                    continue;
                }
                if (even && !drawing.raster.own.two_sided && geom::faces_away(cluster, eye)) {
                    ++last_.clusters_away;
                    continue;
                }
            }
            for (std::uint32_t triangle = 0; triangle < cluster.triangle_count; ++triangle) {
                const std::size_t first = static_cast<std::size_t>(cluster.first_index) + std::size_t{triangle} * 3;
                if (first + 2 >= mesh.indices.size()) break;
                ++last_.triangles;
                Polygon polygon;
                const Assembled made = assemble(drawing, first, polygon);
                if (made.beyond) {
                    ++last_.outside;
                    continue;
                }
                last_.clipped += made.clipped;
                int top = out.height, bottom = -1;
                bool filled = false;
                for (int piece = 1; piece + 1 < made.count; ++piece)
                    if (const auto rows = drawing.raster.fill(polygon[0], polygon[piece], polygon[piece + 1], 0, -1)) filled = true, top = std::min(top, (*rows)[0]), bottom = std::max(bottom, (*rows)[1]);
                if (filled) ++last_.filled;
                else if (made.count >= 3) ++last_.facing_away;
                else ++last_.outside;
                for (int band = top / band_rows; top <= bottom && band <= bottom / band_rows; ++band)
                    bins[static_cast<std::size_t>(band)].push_back({drawing_number, cluster_number, static_cast<std::uint32_t>(first)});
            }
        }
    }
    in_parallel(bands, options.workers, [&](std::size_t band) {
        std::optional<Raster> filling;
        std::uint32_t current = none;
        const int from_row = static_cast<int>(band) * band_rows;
        for (const Binned& one : bins[band]) {
            const Drawing& drawing = drawings[one.drawing];
            if (one.drawing != current) {
                current = one.drawing;
                filling.emplace(drawing.raster);
                filling->stats = &counted[band];
                filling->laid = stage == 2 ? &seen_over[band] : nullptr;
                filling->set_apart = filling->looks ? &looks_.apart[band] : nullptr;
            }
            Polygon polygon;
            const Assembled made = assemble(drawing, one.first, polygon);
            filling->id = {drawing.number, one.cluster, one.first / 3};
            for (int piece = 1; piece + 1 < made.count; ++piece) (void)filling->fill(polygon[0], polygon[piece], polygon[piece + 1], from_row, from_row + band_rows - 1);
        }
    });

    }


    // The surfaces seen through, laid over what is behind them: each pixel's from the nearest on, each taking of
    // the pixel what it hides of what the nearer ones let through — the same light as laying them from the
    // farthest to the nearest, in an order that is the pixel's own (of two as deep, the earlier draw is nearer).
    for (const Stats& of_band : counted) add(last_, of_band);
    for (const std::vector<Laid>& of_band : seen_over) laid_.append_range(of_band);
    if (!laid_.empty()) {
        std::ranges::sort(laid_, [&](const Laid& one, const Laid& other) {
            if (one.what.pixel != other.what.pixel) return one.what.pixel < other.what.pixel;
            if (one.what.depth != other.what.depth) return options.reversed_depth ? one.what.depth > other.what.depth : one.what.depth < other.what.depth;
            if (one.what.id.draw != other.what.id.draw) return one.what.id.draw < other.what.id.draw;
            if (one.what.id.triangle != other.what.id.triangle) return one.what.id.triangle < other.what.id.triangle;
            return one.order < other.order;
        });
        out.through.reserve(laid_.size());
        for (std::size_t first = 0; first < laid_.size();) {
            const std::uint32_t pixel = laid_[first].what.pixel;
            float let = 1;
            Vec3 sum{0, 0, 0};
            std::size_t next = first;
            for (; next < laid_.size() && laid_[next].what.pixel == pixel; ++next) {
                Through what = laid_[next].what;
                const float hides = what.share;
                what.share = hides * let;
                sum = sum + laid_[next].light * what.share;
                let *= 1.0f - hides;
                out.through.push_back(what);
            }
            const Vec3 colour = sum + out.light[pixel] * let;
            out.light[pixel] = colour, out.clear[pixel] *= let;
            out.colour[std::size_t{pixel} * 4] = encoded(colour.x), out.colour[std::size_t{pixel} * 4 + 1] = encoded(colour.y), out.colour[std::size_t{pixel} * 4 + 2] = encoded(colour.z);
            first = next;
        }
    }

    before_ids_.clear(), before_world_.clear();
    for (const scene::Instance& instance : instances) before_ids_.push_back(instance.id), before_world_.push_back(instance.world);
    before_clip_ = clip;
    remembered_ = true;
}

std::span<const Through> through_at(const Targets& targets, int x, int y) noexcept {
    if (x < 0 || y < 0 || x >= targets.width || y >= targets.height) return {};
    const std::uint32_t pixel = static_cast<std::uint32_t>(y) * static_cast<std::uint32_t>(targets.width) + static_cast<std::uint32_t>(x);
    const auto found = std::ranges::equal_range(targets.through, pixel, {}, &Through::pixel);
    return {found.begin(), found.end()};
}

std::optional<Source> at(const Targets& targets, int x, int y) noexcept {
    if (x < 0 || y < 0 || x >= targets.width || y >= targets.height) return std::nullopt;
    const std::size_t pixel = static_cast<std::size_t>(y) * targets.width + x;
    if (pixel >= targets.ids.size()) return std::nullopt;
    const Pixel id = targets.ids[pixel];
    if (id.draw >= targets.draws.size()) return std::nullopt;
    const scene::Draw& draw = targets.draws[id.draw];
    return Source{draw.id, draw.mesh, draw.material, id.cluster, id.triangle, targets.depth[pixel], targets.normal[pixel]};
}

void objects(const Targets& targets, std::vector<std::uint32_t>& out) {
    out.resize(targets.ids.size());
    for (std::size_t pixel = 0; pixel < targets.ids.size(); ++pixel) out[pixel] = targets.ids[pixel].draw < targets.draws.size() ? targets.ids[pixel].draw + 1 : 0;
}
void describe(const Targets& targets, int x, int y, std::string& members) {
    const std::optional<Source> source = at(targets, x, y);
    if (source)
        members += std::format("\"instance\":{},\"mesh\":{},\"material\":{},\"cluster\":{},\"triangle\":{},\"depth\":{},\"normal\":[{},{},{}]", source->instance, source->mesh, source->material,
                               source->cluster, source->triangle, source->depth, source->normal.x, source->normal.y, source->normal.z);
    const std::span<const Through> through = through_at(targets, x, y);
    if (through.empty()) return;
    members += source ? ",\"through\":[" : "\"through\":[";
    for (std::size_t index = 0; index < through.size(); ++index) {
        if (through[index].id.draw >= targets.draws.size()) continue;
        const scene::Draw& draw = targets.draws[through[index].id.draw];
        members += std::format("{}{{\"instance\":{},\"material\":{},\"share\":{}}}", index ? "," : "", draw.id, draw.material, through[index].share);
    }
    members += "]";
}

std::optional<Source> pick(const scene::Scene& scene, const scene::View& view, const Assets& assets, float x, float y, int width, int height) {
    if (width <= 0 || height <= 0) return std::nullopt;
    const std::optional<Mat4> back = math::inverse(view.projection * view.view);
    if (!back) return std::nullopt;
    // The ray through the point: from where it is on the near side of the view's volume to where it is deeper in.
    const float ndc_x = x / static_cast<float>(width) * 2 - 1, ndc_y = 1 - y / static_cast<float>(height) * 2;
    const Vec4 first = *back * Vec4{ndc_x, ndc_y, 0.25f, 1}, second = *back * Vec4{ndc_x, ndc_y, 0.75f, 1};
    if (first.w == 0 || second.w == 0) return std::nullopt;
    const Vec3 one = first.xyz() * (1 / first.w), other = second.xyz() * (1 / second.w);
    const std::optional<Mat4> camera = math::inverse(view.view);
    if (!camera) return std::nullopt;
    const Vec3 eye = math::point(*camera, {0, 0, 0});
    // Along the line of the two, away from the eye (which of the two is nearer depends on the depth's convention).
    const Vec3 line = math::dot(one - eye, one - eye) < math::dot(other - eye, other - eye) ? other - one : one - other;
    const float length = math::length(line);
    if (!(length > 0)) return std::nullopt;
    const geom::Ray ray{eye, line * (1 / length)};
    std::optional<Source> found;
    float nearest = std::numeric_limits<float>::max();
    for (const scene::Instance& instance : scene.instances()) {
        if (instance.hidden || !(instance.layers & view.layers) || instance.mesh >= assets.meshes.size() || instance.mesh >= assets.trees.size() || !assets.meshes[instance.mesh] ||
            !assets.trees[instance.mesh])
            continue;
        const std::optional<float> box = geom::meet(ray, geom::moved(instance.world, instance.bounds));
        if (!box || *box > nearest) continue;
        const std::optional<Mat4> into = math::inverse(instance.world);
        if (!into) continue;
        const geom::Mesh& mesh = assets.meshes[instance.mesh]->mesh;
        // In the mesh's own space, not made of length 1 again: a distance along it is the world's. What the frame
        // draws: fronts only unless the material is seen from both sides — a triangle met from behind is passed
        // through — and not where the material cuts the surface out.
        const geom::Ray within{math::point(*into, ray.from), math::direction(*into, ray.along)};
        const Material* material = instance.material < assets.materials.size() ? &assets.materials[instance.material] : nullptr;
        const Texture* cover = material ? cover_of(*material, material->texture < assets.textures.size() ? assets.textures[material->texture] : nullptr, mesh) : nullptr;
        const auto front = [&](std::uint32_t triangle) -> std::optional<float> {
            const std::array<std::uint32_t, 3> corner{mesh.indices[triangle * 3], mesh.indices[triangle * 3 + 1], mesh.indices[triangle * 3 + 2]};
            const Vec3 a = mesh.positions[corner[0]], b = mesh.positions[corner[1]], c = mesh.positions[corner[2]];
            if (!(material && material->two_sided) && math::dot(math::cross(b - a, c - a), within.along) >= 0) return std::nullopt;
            const std::optional<float> distance = geom::meet(within, a, b, c);
            return distance && material && material->cutout > 0 && !there(within, mesh, corner, *distance, *material, cover) ? std::nullopt : distance;
        };
        const std::optional<geom::RayHit> hit = geom::nearest(*assets.trees[instance.mesh], within, front, nearest);
        if (!hit || hit->distance >= nearest) continue;
        nearest = hit->distance;
        const Vec3 a = mesh.positions[mesh.indices[hit->item * 3]], b = mesh.positions[mesh.indices[hit->item * 3 + 1]], c = mesh.positions[mesh.indices[hit->item * 3 + 2]];
        const Vec4 clip = view.projection * view.view * Vec4{ray.from + ray.along * hit->distance, 1};
        Vec3 faces = math::normalized(math::direction(math::transposed(*into), math::cross(b - a, c - a)));
        if (math::dot(faces, ray.along) > 0) faces = faces * -1.0f;  // met from behind (a surface seen from both sides): the side that was met
        found = Source{instance.id, instance.mesh, instance.material, none, hit->item, clip.w != 0 ? clip.z / clip.w : 0.0f, faces};
    }
    return found;
}

void shown(const Targets& targets, std::vector<Shown>& out) {
    out.assign(targets.draws.size(), {});
    for (int y = 0; y < targets.height; ++y)
        for (int x = 0; x < targets.width; ++x) {
            const std::uint32_t draw = targets.ids[static_cast<std::size_t>(y) * targets.width + x].draw;
            if (draw >= out.size()) continue;
            Shown& one = out[draw];
            if (!one.pixels) one.x0 = x, one.y0 = y, one.x1 = x + 1, one.y1 = y + 1;
            one.x0 = std::min(one.x0, x), one.x1 = std::max(one.x1, x + 1), one.y1 = y + 1;
            ++one.pixels;
        }
    // A surface seen through reached the frame at each pixel it is laid over.
    for (std::size_t index = 0; index < targets.through.size(); ++index) {
        const Through& what = targets.through[index];
        if (what.id.draw >= out.size() || targets.width <= 0) continue;
        // Once a pixel, however many of its triangles lie over one another there.
        bool counted = false;
        for (std::size_t before = index; before-- > 0 && targets.through[before].pixel == what.pixel && !counted;) counted = targets.through[before].id.draw == what.id.draw;
        if (counted) continue;
        const int x = static_cast<int>(what.pixel % static_cast<std::uint32_t>(targets.width)), y = static_cast<int>(what.pixel / static_cast<std::uint32_t>(targets.width));
        Shown& one = out[what.id.draw];
        if (!one.pixels) one.x0 = x, one.y0 = y, one.x1 = x + 1, one.y1 = y + 1;
        one.x0 = std::min(one.x0, x), one.x1 = std::max(one.x1, x + 1), one.y0 = std::min(one.y0, y), one.y1 = std::max(one.y1, y + 1);
        ++one.pixels;
    }
    for (std::size_t draw = 0; draw < out.size(); ++draw) out[draw].instance = targets.draws[draw].id;
    std::erase_if(out, [](const Shown& one) { return one.pixels == 0; });
    std::ranges::sort(out, {}, &Shown::instance);
}

Vec2 jitter_of(std::uint32_t number) noexcept {
    // Halton's sequence: a number's digits in a base, mirrored about the point.
    const auto mirrored = [](std::uint32_t index, std::uint32_t base) {
        float share = 1, value = 0;
        while (index) share /= static_cast<float>(base), value += share * static_cast<float>(index % base), index /= base;
        return value;
    };
    const std::uint32_t index = number % 16 + 1;
    return {mirrored(index, 2) - 0.5f, mirrored(index, 3) - 0.5f};
}

Temporal::Told Temporal::resolve(const Targets& frame, std::vector<std::uint8_t>& colour) {
    Told told;
    const std::size_t pixels = static_cast<std::size_t>(frame.width) * frame.height;
    colour.resize(pixels * 4);
    const bool begun = width_ == frame.width && height_ == frame.height && light_.size() == pixels;
    next_.resize(pixels), next_who_.resize(pixels), next_age_.resize(pixels);
    const auto who_at = [&](std::size_t pixel) -> Id {
        const std::uint32_t draw = frame.ids[pixel].draw;
        return draw < frame.draws.size() ? frame.draws[draw].id : 0;
    };
    // Whether the last result had this instance at the place or beside it. Beside counts: at a thing's edge the
    // sample falls on it one frame and off it the next, and the edge is exactly where frames are to be gathered.
    const auto about = [&](int at_x, int at_y, Id who) {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = at_x + dx, ny = at_y + dy;
                if (nx >= 0 && ny >= 0 && nx < width_ && ny < height_ && who_[static_cast<std::size_t>(ny) * width_ + nx] == who) return true;
            }
        return false;
    };
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x) {
            const std::size_t pixel = static_cast<std::size_t>(y) * frame.width + x;
            const Vec3 now = frame.light[pixel];
            const Id who = who_at(pixel);
            Vec3 result = now;
            std::uint16_t age = 0;
            if (begun) {
                // Where this surface was in the last result.
                const float was_x = static_cast<float>(x) + 0.5f - frame.velocity[pixel].x, was_y = static_cast<float>(y) + 0.5f - frame.velocity[pixel].y;
                const int near_x = static_cast<int>(std::floor(was_x)), near_y = static_cast<int>(std::floor(was_y));
                if (near_x < 0 || near_y < 0 || near_x >= width_ || near_y >= height_) {
                    ++told.outside;
                } else if (!about(near_x, near_y, who)) {
                    ++told.another;
                } else {
                    // Its light there: between the four results about the place (at a pixel's middle, that pixel's).
                    const float fx = was_x - 0.5f, fy = was_y - 0.5f;
                    const int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, width_ - 1), y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, height_ - 1);
                    const int x1 = std::min(x0 + 1, width_ - 1), y1 = std::min(y0 + 1, height_ - 1);
                    const float share_x = std::clamp(fx - static_cast<float>(x0), 0.0f, 1.0f), share_y = std::clamp(fy - static_cast<float>(y0), 0.0f, 1.0f);
                    const auto past = [&](int px, int py) { return light_[static_cast<std::size_t>(py) * width_ + px]; };
                    Vec3 carried = math::mix(math::mix(past(x0, y0), past(x1, y0), share_x), math::mix(past(x0, y1), past(x1, y1), share_x), share_y);
                    // Held to what the frame shows about this pixel: what has changed does not linger.
                    Vec3 low = now, high = now;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int nx = std::clamp(x + dx, 0, frame.width - 1), ny = std::clamp(y + dy, 0, frame.height - 1);
                            const Vec3 beside = frame.light[static_cast<std::size_t>(ny) * frame.width + nx];
                            low = {std::min(low.x, beside.x), std::min(low.y, beside.y), std::min(low.z, beside.z)};
                            high = {std::max(high.x, beside.x), std::max(high.y, beside.y), std::max(high.z, beside.z)};
                        }
                    carried = {std::clamp(carried.x, low.x, high.x), std::clamp(carried.y, low.y, high.y), std::clamp(carried.z, low.z, high.z)};
                    age = static_cast<std::uint16_t>(std::min<int>(age_[static_cast<std::size_t>(near_y) * width_ + near_x] + 1, 1000));
                    const float share = std::max(1.0f / static_cast<float>(age + 1), least);
                    result = math::mix(carried, now, share);
                    ++told.carried;
                }
            }
            next_[pixel] = result, next_who_[pixel] = who, next_age_[pixel] = age;
            colour[pixel * 4] = encoded(result.x), colour[pixel * 4 + 1] = encoded(result.y), colour[pixel * 4 + 2] = encoded(result.z), colour[pixel * 4 + 3] = 255;
        }
    light_.swap(next_), who_.swap(next_who_), age_.swap(next_age_);
    width_ = frame.width, height_ = frame.height;
    return told;
}

namespace {
// Each next size of a texture whose finest is made: half as wide and as high (one at least), a texel the mean of
// those it covers.
void sized(Texture& texture, bool covered, int from_wide = 0, int from_high = 0) {
    // Each next size: half as wide and as high (one at least), a texel the mean of those it covers — after the
    // last size there is (of `from_wide` × `from_high`; none said: the finest).
    for (int wide = from_wide ? from_wide : texture.width, high = from_high ? from_high : texture.height; wide > 1 || high > 1;) {
        const int next_wide = std::max(wide / 2, 1), next_high = std::max(high / 2, 1);
        const std::uint32_t from = texture.sizes.back();
        texture.sizes.push_back(static_cast<std::uint32_t>(texture.light.size()));
        for (int y = 0; y < next_high; ++y)
            for (int x = 0; x < next_wide; ++x) {
                const int x0 = std::min(x * 2, wide - 1), x1 = std::min(x * 2 + 1, wide - 1), y0 = std::min(y * 2, high - 1), y1 = std::min(y * 2 + 1, high - 1);
                const auto of = [&](int at_x, int at_y) { return texture.light[from + static_cast<std::size_t>(at_y) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(at_x)]; };
                texture.light.push_back((of(x0, y0) + of(x1, y0) + of(x0, y1) + of(x1, y1)) * 0.25f);
                if (covered) {
                    const auto hides = [&](int at_x, int at_y) { return texture.cover[from + static_cast<std::size_t>(at_y) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(at_x)]; };
                    texture.cover.push_back((hides(x0, y0) + hides(x1, y0) + hides(x0, y1) + hides(x1, y1)) * 0.25f);
                }
            }
        wide = next_wide, high = next_high;
    }
}
}  // namespace

std::optional<Texture> Texture::made(std::span<const std::uint8_t> rgba, int width, int height, Coding coding) {
    const std::array<std::span<const std::uint8_t>, 1> finest{rgba};
    return made_of_sizes(finest, width, height, coding);
}

std::optional<Texture> Texture::made_of_sizes(std::span<const std::span<const std::uint8_t>> given, int width, int height, Coding coding) {
    if (width <= 0 || height <= 0 || given.empty()) return std::nullopt;
    const auto extent = [](int side, std::size_t size) { return std::max(side >> std::min<std::size_t>(size, 30), 1); };
    for (std::size_t size = 0; size < given.size(); ++size) {
        if (given[size].size() < static_cast<std::size_t>(extent(width, size)) * static_cast<std::size_t>(extent(height, size)) * 4) return std::nullopt;
        if (size > 0 && extent(width, size - 1) == 1 && extent(height, size - 1) == 1) return std::nullopt;  // past a texel
    }
    // The display's curve taken off, by a table of mlibs.math's.
    static const std::array<float, 256> decoded = [] {
        std::array<float, 256> table{};
        for (std::size_t byte = 0; byte < table.size(); ++byte) table[byte] = math::color::linear_of_byte(static_cast<std::uint8_t>(byte));
        return table;
    }();
    Texture texture;
    texture.width = width, texture.height = height;
    texture.light.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4 / 3 + 2);
    // Whether it hides anywhere, at any size given.
    bool covered = false;
    for (std::size_t size = 0; size < given.size() && coding == Coding::colour && !covered; ++size)
        for (std::size_t texel = 0; texel < static_cast<std::size_t>(extent(width, size)) * static_cast<std::size_t>(extent(height, size)) && !covered; ++texel) covered = given[size][texel * 4 + 3] != 255;
    for (std::size_t size = 0; size < given.size(); ++size) {
        const std::span<const std::uint8_t> rgba = given[size];
        const std::size_t texels = static_cast<std::size_t>(extent(width, size)) * static_cast<std::size_t>(extent(height, size)), first = texture.light.size();
        texture.sizes.push_back(static_cast<std::uint32_t>(first));
        for (std::size_t texel = 0; texel < texels; ++texel)
            texture.light.push_back(coding == Coding::colour ? Vec3{decoded[rgba[texel * 4]], decoded[rgba[texel * 4 + 1]], decoded[rgba[texel * 4 + 2]]}
                                                             : Vec3{static_cast<float>(rgba[texel * 4]) / 255.0f, static_cast<float>(rgba[texel * 4 + 1]) / 255.0f, static_cast<float>(rgba[texel * 4 + 2]) / 255.0f});
        if (covered)
            for (std::size_t texel = 0; texel < texels; ++texel) {
                const float hides = static_cast<float>(rgba[texel * 4 + 3]) / 255.0f;
                texture.cover.push_back(hides);
                texture.light[first + texel] = texture.light[first + texel] * hides;
            }
    }
    sized(texture, covered, extent(width, given.size() - 1), extent(height, given.size() - 1));
    return texture;
}

std::optional<Texture> Texture::of_light(std::span<const Vec3> light, int width, int height) {
    if (width <= 0 || height <= 0 || light.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) return std::nullopt;
    Texture texture;
    texture.width = width, texture.height = height, texture.across = Edge::stops, texture.down = Edge::stops;
    texture.sizes.push_back(0);
    texture.light.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4 / 3 + 2);
    texture.light.assign(light.begin(), light.begin() + static_cast<std::ptrdiff_t>(width) * height);
    sized(texture, false);
    return texture;
}

std::optional<Texture> Texture::of_light(std::span<const Vec3> light, std::span<const float> there, int width, int height) {
    const std::size_t texels = static_cast<std::size_t>(std::max(width, 0)) * static_cast<std::size_t>(std::max(height, 0));
    if (width <= 0 || height <= 0 || light.size() < texels || there.size() < texels) return std::nullopt;
    Texture texture;
    texture.width = width, texture.height = height, texture.across = Edge::stops, texture.down = Edge::stops;
    texture.sizes.push_back(0);
    texture.light.reserve(texels * 4 / 3 + 2), texture.cover.reserve(texels * 4 / 3 + 2);
    for (std::size_t texel = 0; texel < texels; ++texel) {
        const float held = std::clamp(there[texel], 0.0f, 1.0f);
        texture.light.push_back(light[texel] * held), texture.cover.push_back(held);
    }
    sized(texture, true);
    return texture;
}

namespace {

constexpr float between(float from, float to, float share) noexcept { return from + (to - from) * share; }

// A picture's light at `uv` for a pixel covering `footprint` texels across — between four texels of a size,
// between two sizes — and with it, where the picture has one, its cover there by the same shares. With a cover
// the light is each texel's times its cover (`Texture::cover`): what comes back is that sum, not yet divided.
Texture::Seen held(const Texture& texture, Vec2 uv, float footprint) noexcept {
    if (texture.sizes.empty()) return {{1, 1, 1}, 1};
    // The size whose texels are a pixel across or just under, and how far toward the next: a footprint of 1 or
    // less is the finest, of 2 the next, of 3 halfway between that and the one of 4.
    std::size_t size = 0;
    float covers = footprint > 1 ? footprint : 1.0f;
    while (covers >= 2 && size + 1 < texture.sizes.size()) covers *= 0.5f, ++size;
    const float toward_next = size + 1 < texture.sizes.size() ? covers - 1.0f : 0.0f;
    const bool covered = !texture.cover.empty();
    const auto within = [&](std::size_t which) {
        const int wide = std::max(texture.width >> which, 1), high = std::max(texture.height >> which, 1);
        // Between the four texels about the place; a texel's middle is its own colour. Past an edge: the picture
        // again, the picture turned about, or the edge's texels (`Edge`).
        struct Along {
            int   first = 0, second = 0;
            float share = 0;
        };
        const auto along = [](float coordinate, int count, Edge edge) {
            float within = coordinate - std::floor(coordinate);
            if (edge == Edge::mirrors) {
                const float twice = coordinate - 2.0f * std::floor(coordinate * 0.5f);  // 0 … 2
                within = twice > 1.0f ? 2.0f - twice : twice;
            } else if (edge == Edge::stops) {
                within = std::clamp(coordinate, 0.0f, 1.0f);
            }
            const float at = within * static_cast<float>(count) - 0.5f, floor_at = std::floor(at);
            const int   first = static_cast<int>(floor_at);
            if (edge == Edge::repeats) return Along{((first % count) + count) % count, (((first + 1) % count) + count) % count, at - floor_at};
            return Along{std::clamp(first, 0, count - 1), std::clamp(first + 1, 0, count - 1), at - floor_at};
        };
        const Along across = along(uv.x, wide, texture.across), down = along(uv.y, high, texture.down);
        const float share_x = across.share, share_y = down.share;
        const int   x0 = across.first, x1 = across.second, y0 = down.first, y1 = down.second;
        const auto place = [&](int tx, int ty) { return texture.sizes[which] + static_cast<std::size_t>(ty) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(tx); };
        const auto of = [&](int tx, int ty) { return texture.light[place(tx, ty)]; };
        Texture::Seen found{math::mix(math::mix(of(x0, y0), of(x1, y0), share_x), math::mix(of(x0, y1), of(x1, y1), share_x), share_y), 1};
        if (covered) {
            const auto hides = [&](int tx, int ty) { return texture.cover[place(tx, ty)]; };
            found.cover = between(between(hides(x0, y0), hides(x1, y0), share_x), between(hides(x0, y1), hides(x1, y1), share_x), share_y);
        }
        return found;
    };
    const Texture::Seen here = within(size);
    if (!(toward_next > 0)) return here;
    const Texture::Seen next = within(size + 1);
    return {math::mix(here.light, next.light, toward_next), covered ? between(here.cover, next.cover, toward_next) : 1.0f};
}

// The light of what is there: the sum over its cover (a place wholly clear has no light of its own).
Texture::Seen parted(const Texture& texture, Texture::Seen sum) noexcept {
    if (texture.cover.empty()) return sum;
    return {sum.cover > 0 ? sum.light * (1.0f / sum.cover) : sum.light, sum.cover};
}

}  // namespace

Vec3 Texture::at(Vec2 uv, float footprint) const noexcept { return parted(*this, held(*this, uv, footprint)).light; }
Texture::Seen Texture::seen_at(Vec2 uv, float footprint) const noexcept { return parted(*this, held(*this, uv, footprint)); }

float Texture::cover_at(Vec2 uv) const noexcept { return cover.empty() ? 1.0f : held(*this, uv, 1).cover; }

Vec3 Texture::over(Vec2 uv, Vec2 right, Vec2 down) const noexcept { return seen(uv, right, down).light; }

Texture::Seen Texture::seen(Vec2 uv, Vec2 right, Vec2 down) const noexcept {
    const float wide = static_cast<float>(width), high = static_cast<float>(height);
    const float across = std::sqrt(right.x * right.x * wide * wide + right.y * right.y * high * high);
    const float along = std::sqrt(down.x * down.x * wide * wide + down.y * down.y * high * high);
    if (!(across == across) || !(along == along)) return parted(*this, held(*this, uv, 1));
    // The strip a pixel covers: its length the longer of the two ways, its width the shorter.
    const Vec2 lengthwise = across >= along ? right : down;
    const float longer = std::max(across, along), shorter = std::max(std::min(across, along), 1e-6f);
    const float places = std::clamp(std::ceil(longer / shorter), 1.0f, 8.0f);
    const float footprint = longer / places;
    if (places <= 1) return parted(*this, held(*this, uv, footprint));
    Seen sum{{0, 0, 0}, 0};
    for (float place = 0; place < places; place += 1) {
        const float aside = (place + 0.5f) / places - 0.5f;
        const Seen there = held(*this, {uv.x + lengthwise.x * aside, uv.y + lengthwise.y * aside}, footprint);
        sum.light = sum.light + there.light, sum.cover += there.cover;
    }
    return parted(*this, {sum.light * (1.0f / places), sum.cover * (1.0f / places)});
}

namespace {

// One box pass along a line of `count` values `stride` apart: each becomes the mean of those within `radius` of
// it, what is past either end counted as dark. Summed afresh for each value, in one order: no error carried along.
// The mean of what is within `radius` of each place of a line. The sum slides: a place comes in, one goes out — in
// doubles, where floats of a picture's range add and leave with nothing lost that a float shows — so a wide spread costs what a
// narrow one does.
void box_line(const Vec3* from, Vec3* into, int count, int radius) noexcept {
    const double share = 1.0 / static_cast<double>(radius * 2 + 1);
    double x = 0, y = 0, z = 0;
    for (int index = 0; index < std::min(radius, count); ++index) x += from[index].x, y += from[index].y, z += from[index].z;
    for (int index = 0; index < count; ++index) {
        if (index + radius < count) x += from[index + radius].x, y += from[index + radius].y, z += from[index + radius].z;
        if (index - radius - 1 >= 0) x -= from[index - radius - 1].x, y -= from[index - radius - 1].y, z -= from[index - radius - 1].z;
        into[index] = {static_cast<float>(x * share), static_cast<float>(y * share), static_cast<float>(z * share)};
    }
}

// Down the columns, a few side by side so that each row is read in memory's order.
constexpr std::size_t together = 16;
// `box_line`, down `columns` columns of a picture `wide` across and `tall` down at once: each column's own sums, in the
// same order as a line's.
void box_columns(const Vec3* from, Vec3* into, int wide, int tall, std::size_t columns, int radius) noexcept {
    const double share = 1.0 / static_cast<double>(radius * 2 + 1);
    std::array<std::array<double, 3>, together> sum{};
    const auto row = [wide](int index) { return static_cast<std::size_t>(index) * static_cast<std::size_t>(wide); };
    const auto add = [&](int index) {
        const Vec3* line = from + row(index);
        for (std::size_t column = 0; column < columns; ++column) sum[column][0] += line[column].x, sum[column][1] += line[column].y, sum[column][2] += line[column].z;
    };
    for (int index = 0; index < std::min(radius, tall); ++index) add(index);
    for (int index = 0; index < tall; ++index) {
        if (index + radius < tall) add(index + radius);
        if (index - radius - 1 >= 0) {
            const Vec3* line = from + row(index - radius - 1);
            for (std::size_t column = 0; column < columns; ++column) sum[column][0] -= line[column].x, sum[column][1] -= line[column].y, sum[column][2] -= line[column].z;
        }
        Vec3* line = into + row(index);
        for (std::size_t column = 0; column < columns; ++column)
            line[column] = {static_cast<float>(sum[column][0] * share), static_cast<float>(sum[column][1] * share), static_cast<float>(sum[column][2] * share)};
    }
}

}  // namespace

std::uint32_t Glow::gather(std::span<const Vec3> light, int width, int height, const Bloom& bloom, int radius) {
    const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    spread_.assign(pixels, Vec3{0, 0, 0});
    other_.resize(pixels);
    const auto tall = static_cast<std::size_t>(height), wide = static_cast<std::size_t>(width);
    std::atomic<std::uint32_t> bright = 0;
    in_parallel(tall, bloom.workers, [&](std::size_t y) {
        std::uint32_t in_row = 0;
        for (std::size_t pixel = y * wide; pixel < (y + 1) * wide; ++pixel) {
            const Vec3 here = light[pixel];
            const float brightest = std::max({here.x, here.y, here.z});
            if (!(brightest > bloom.threshold)) continue;
            spread_[pixel] = here * ((brightest - bloom.threshold) / brightest);
            ++in_row;
        }
        bright += in_row;
    });
    if (bright == 0) return 0;
    for (int pass = 0; pass < 3; ++pass) {
        in_parallel(tall, bloom.workers, [&](std::size_t y) { box_line(&spread_[y * wide], &other_[y * wide], width, radius); });
        in_parallel((wide + together - 1) / together, bloom.workers, [&](std::size_t group) {
            const std::size_t from = group * together;
            box_columns(other_.data() + from, spread_.data() + from, width, height, std::min(together, wide - from), radius);
        });
    }
    return bright;
}

Glow::Told Glow::show(std::span<const Vec3> light, int width, int height, const Develop& how, std::vector<std::uint8_t>& colour) {
    const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const auto across = static_cast<std::size_t>(std::max(width, 0)), down = static_cast<std::size_t>(std::max(height, 0));
    colour.resize(pixels * 4);
    const Bloom& bloom = how.bloom;
    Told told;
    // What is added to each pixel before all else: nothing, the one spread, or the lens's three.
    const std::vector<Vec3>* spread = nullptr;
    float strength = 0;
    if (bloom.strength > 0 && !bloom.wide) {
        if (const int radius = static_cast<int>(bloom.radius); radius >= 1) told.bright = gather(light, width, height, bloom, radius), spread = &spread_, strength = bloom.strength;
    } else if (bloom.strength > 0) {
        for (const Vec2 one : lens_spreads) {
            const int radius = static_cast<int>(bloom.radius * one.x);
            if (radius < 1) continue;
            told.bright = gather(light, width, height, bloom, radius);
            if (!spread) lens_.assign(pixels, Vec3{0, 0, 0}), spread = &lens_, strength = bloom.strength;
            in_parallel(down, bloom.workers, [&](std::size_t row) {
                for (std::size_t pixel = row * across; pixel < (row + 1) * across; ++pixel) lens_[pixel] = lens_[pixel] + spread_[pixel] * one.y;
            });
        }
    }
    const Tone& tone = how.tone;
    const bool graded = !(how.grade == Grade{}), grained = how.grain > 0;
    // The grade's colours, their own lightness taken out of them, so that they lean and do not lighten.
    constexpr float middle = 0.18f;
    const auto bright_of = [](Vec3 of) { return 0.2126f * of.x + 0.7152f * of.y + 0.0722f * of.z; };
    const auto even = [&](Vec3 of) { return of * (1 / std::max(bright_of(of), 1e-4f)); };
    const Vec3 shadows = even(how.grade.shadows), lights = even(how.grade.lights);
    const auto bent = [&](float value) { return value > 0 ? middle * static_cast<float>(mlibs::math::det::pow(static_cast<double>(value / middle), static_cast<double>(how.grade.contrast))) : 0.0f; };
    // A number a grain, about 0, for each place of one frame; a pixel sees four, so that a grain is wider than a pixel.
    const auto grain = [&how](std::size_t x, std::size_t y) {
        const std::uint64_t bits = math::finalize((static_cast<std::uint64_t>(x) << 32 | static_cast<std::uint64_t>(y)) + how.frame * math::golden);
        return static_cast<float>(bits & 0xffff) / 65535.0f + static_cast<float>(bits >> 16 & 0xffff) / 65535.0f - 1;
    };
    // The frame's grains, a row more and a column more than the picture: each pixel sees the four about it.
    const std::size_t grains = across + 1;
    if (grained) {
        grain_.resize(grains * (down + 1));
        in_parallel(down + 1, bloom.workers, [&](std::size_t row) {
            for (std::size_t x = 0; x < grains; ++x) grain_[row * grains + x] = grain(x, row);
        });
    }
    in_parallel(down, bloom.workers, [&](std::size_t row) {
    const float* const above = grained ? grain_.data() + row * grains : nullptr;
    const float* const below = grained ? above + grains : nullptr;
    const float low = 2 * (static_cast<float>(row) + 0.5f) / static_cast<float>(height) - 1;
    for (std::size_t column = 0; column < across; ++column) {
        const std::size_t pixel = row * across + column;
        Vec3 shown = light[pixel];
        if (spread) shown = shown + (*spread)[pixel] * strength;
        if (how.vignette > 0) {
            const float aside = 2 * (static_cast<float>(column) + 0.5f) / static_cast<float>(width) - 1, far = (aside * aside + low * low) / 2;
            shown = shown * (1 - how.vignette * far * far * (3 - 2 * far));
        }
        if (graded) {
            const Vec3 now = how.grade.contrast == 1 ? shown : Vec3{bent(shown.x), bent(shown.y), bent(shown.z)};
            const float level = bright_of(now);
            const Vec3 coloured = Vec3{level, level, level} + (now - Vec3{level, level, level}) * how.grade.saturation;
            const float lit = level / (level + middle);
            const Vec3 lean = shadows * (1 - lit) + lights * lit;
            shown = {std::max(coloured.x * lean.x, 0.0f), std::max(coloured.y * lean.y, 0.0f), std::max(coloured.z * lean.z, 0.0f)};
        }
        if (grained) {
            const float level = bright_of(shown);
            const float seen = 4 * middle * level / ((level + middle) * (level + middle));  // 1 at the middle grey, less either way
            shown = shown * std::max(0.0f, 1 + how.grain * seen * (above[column] + above[column + 1] + below[column] + below[column + 1]));
        }
        if (tone.filmic || tone.neutral || tone.exposure != 1) shown = tone.of(shown);
        if (tone.dithered) {
            const float step = unevenly(static_cast<int>(column), static_cast<int>(row));
            const auto level = [&](float linear) { return static_cast<std::uint8_t>(std::min(255.0f, shown_as(linear) + step)); };
            colour[pixel * 4] = level(shown.x), colour[pixel * 4 + 1] = level(shown.y), colour[pixel * 4 + 2] = level(shown.z), colour[pixel * 4 + 3] = 255;
            continue;
        }
        colour[pixel * 4] = encoded(shown.x), colour[pixel * 4 + 1] = encoded(shown.y), colour[pixel * 4 + 2] = encoded(shown.z), colour[pixel * 4 + 3] = 255;
    }
    });
    return told;
}


void bend(const geom::Mesh& rest, std::span<const Mat4> skin, geom::Mesh& out) {
    const std::size_t count = rest.positions.size();
    if (out.positions.size() != count || out.indices.size() != rest.indices.size() || out.normals.size() != rest.normals.size() || out.tangents.size() != rest.tangents.size()) out = rest;
    const bool bends = rest.joints.size() == count && rest.weights.size() == count;
    for (std::size_t corner = 0; corner < count; ++corner) {
        if (!bends) {
            out.positions[corner] = rest.positions[corner];
            if (!rest.normals.empty()) out.normals[corner] = rest.normals[corner];
            if (!rest.tangents.empty()) out.tangents[corner] = rest.tangents[corner];
            continue;
        }
        // The joints' matrices weighed: what moves this corner.
        std::array<float, 12> sum{};
        const std::array<float, 4> shares{rest.weights[corner].x, rest.weights[corner].y, rest.weights[corner].z, rest.weights[corner].w};
        for (std::size_t which = 0; which < 4; ++which) {
            const std::uint16_t joint = rest.joints[corner][which];
            if (shares[which] == 0 || joint >= skin.size()) continue;
            for (std::size_t column = 0; column < 4; ++column)
                for (std::size_t row = 0; row < 3; ++row) sum[column * 3 + row] += skin[joint].at(column, row) * shares[which];
        }
        const Vec3 across{sum[0], sum[1], sum[2]}, up{sum[3], sum[4], sum[5]}, out_of{sum[6], sum[7], sum[8]};
        const Vec3 at = rest.positions[corner];
        out.positions[corner] = across * at.x + up * at.y + out_of * at.z + Vec3{sum[9], sum[10], sum[11]};
        if (!rest.normals.empty()) {
            // The cofactor: det × the inverse transposed, turned the right way where the matrix turns a surface over.
            const Vec3 normal = rest.normals[corner];
            const Vec3 first = math::cross(up, out_of), second = math::cross(out_of, across), third = math::cross(across, up);
            const float determinant = math::dot(across, first);
            const Vec3 bent = (first * normal.x + second * normal.y + third * normal.z) * (determinant < 0 ? -1.0f : 1.0f);
            out.normals[corner] = math::dot(bent, bent) > 0 ? math::normalized(bent) : normal;
        }
        if (!rest.tangents.empty()) {
            const Vec4 tangent = rest.tangents[corner];
            const Vec3 bent = across * tangent.x + up * tangent.y + out_of * tangent.z;
            out.tangents[corner] = math::dot(bent, bent) > 0 ? Vec4{math::normalized(bent), tangent.w} : tangent;
        }
    }
}

void bend(const geom::ClusteredMesh& rest, std::span<const Mat4> skin, geom::ClusteredMesh& out, std::vector<Vec3>& room) {
    bend(rest.mesh, skin, out.mesh);
    if (out.clusters.size() != rest.clusters.size()) out.clusters = rest.clusters;
    geom::refit(out, room);
}

void morph(const geom::Mesh& rest, std::span<const float> weights, geom::Mesh& out) {
    const std::size_t count = rest.positions.size();
    if (out.positions.size() != count || out.indices.size() != rest.indices.size() || out.normals.size() != rest.normals.size() || out.tangents.size() != rest.tangents.size()) out = rest;
    for (std::size_t corner = 0; corner < count; ++corner) {
        Vec3 at = rest.positions[corner];
        Vec3 normal = rest.normals.empty() ? Vec3{} : rest.normals[corner];
        Vec4 tangent = rest.tangents.empty() ? Vec4{} : rest.tangents[corner];
        bool turned = false, swung = false;  // a normal, a tangent moved: made of length 1 again
        // Each target's move at its weight, in the targets' order.
        for (std::size_t target = 0; target < rest.targets.size() && target < weights.size(); ++target) {
            const float weight = weights[target];
            if (weight == 0) continue;
            const geom::MorphTarget& moves = rest.targets[target];
            if (!moves.positions.empty()) at = at + moves.positions[corner] * weight;
            if (!moves.normals.empty() && !rest.normals.empty()) normal = normal + moves.normals[corner] * weight, turned = true;
            if (!moves.tangents.empty() && !rest.tangents.empty()) {
                const Vec3 move = moves.tangents[corner] * weight;
                tangent = {tangent.x + move.x, tangent.y + move.y, tangent.z + move.z, tangent.w}, swung = true;
            }
        }
        out.positions[corner] = at;
        if (!rest.normals.empty()) out.normals[corner] = turned && math::dot(normal, normal) > 0 ? math::normalized(normal) : rest.normals[corner];
        if (!rest.tangents.empty()) {
            const Vec3 direction{tangent.x, tangent.y, tangent.z};
            out.tangents[corner] = swung && math::dot(direction, direction) > 0 ? Vec4{math::normalized(direction), tangent.w} : rest.tangents[corner];
        }
    }
}

void morph(const geom::ClusteredMesh& rest, std::span<const float> weights, geom::ClusteredMesh& out, std::vector<Vec3>& room) {
    morph(rest.mesh, weights, out.mesh);
    if (out.clusters.size() != rest.clusters.size()) out.clusters = rest.clusters;
    geom::refit(out, room);
}

}  // namespace mrender::mesh
