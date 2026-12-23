module mrender.particle;

import std;
import mlibs.math;

namespace mrender::particle {

namespace {

namespace math = mlibs::math;
using math::Mat4;
using math::Vec2;

// One particle as the eye sees it — or one of those it is laid as along its way —: its middle in the eye's space, half its
// width, its turn undone, its light.
struct Placed {
    Vec3          middle;     // in the eye's space (looking down −z)
    float         half = 0;
    float         cos_turn = 1, sin_turn = 0;
    float         distance = 0;  // −middle.z: how far in front of the eye
    std::uint32_t batch = 0, index = 0;
    Vec4          colour;
};

// The eye's way through a pixel's middle, in the eye's space (any length; z below 0 ahead).
struct Rays {
    Mat4  inverse;
    int   width = 0, height = 0;
    [[nodiscard]] Vec4 through(float x, float y, float depth) const noexcept {
        const float across = x / static_cast<float>(width) * 2 - 1, up = 1 - y / static_cast<float>(height) * 2;
        return inverse * Vec4{across, up, depth, 1};
    }
};

// Where the eye's ray through (x, y) meets the particle's square, in the square's own measure (−1 … 1 each way
// inside): u to the right, v up; and how far along the ray that is.
struct Met {
    Vec2  at;
    float far = 0;
};
// The way of the eye's ray through (x, y), or all 0 where it goes nowhere ahead.
Vec3 along_of(const Rays& rays, float x, float y) noexcept {
    const Vec4 way = rays.through(x, y, 0.5f);
    if (!(way.w != 0)) return {0, 0, 0};
    const Vec3 along{way.x / way.w, way.y / way.w, way.z / way.w};
    return along.z < 0 ? along : Vec3{0, 0, 0};
}
// `length`: that of `along`.
std::optional<Met> on_square(Vec3 along, float length, const Placed& placed) noexcept {
    if (!(along.z < 0)) return std::nullopt;
    const float reach = placed.middle.z / along.z;
    const float right = along.x * reach - placed.middle.x, up = along.y * reach - placed.middle.y;
    // Turned back by the particle's turn.
    const float u = (right * placed.cos_turn + up * placed.sin_turn) / placed.half, v = (up * placed.cos_turn - right * placed.sin_turn) / placed.half;
    return Met{{u, v}, length * reach};
}

// A round spot: whole to half its radius, then down to nothing at its edge (smoothly).
float spot(Vec2 at) noexcept {
    const float radius = std::sqrt(at.x * at.x + at.y * at.y);
    if (radius >= 1) return 0;
    if (radius <= 0.5f) return 1;
    const float edge = (radius - 0.5f) * 2;
    return 1 - edge * edge * (3 - 2 * edge);
}

struct Shape {
    Vec3  light;  // what it gives here, before its colour and fading (times its cover)
    float cover = 0;
};
Shape shape_at(const Batch& batch, Vec2 at, float footprint) noexcept {
    if (!(at.x >= -1 && at.x <= 1 && at.y >= -1 && at.y <= 1)) return {};
    if (!batch.sprite) {
        const float cover = spot(at);
        return {{cover, cover, cover}, cover};
    }
    // `seen_at` gives the light of what is there; the shape's light is what it gives, so times its cover — as the
    // spot's (a half-clear texel adds half its light, and lays on half).
    const mesh::Texture::Seen seen = batch.sprite->seen_at({(at.x + 1) * 0.5f, (1 - at.y) * 0.5f}, footprint);
    return {seen.light * seen.cover, seen.cover};
}

constexpr std::size_t together = 8192;  // particles a thread takes at a time
constexpr int         band_rows = 8;    // rows a thread draws at a time

// Of a batch, the particles one thread takes at a time, and where they are placed.
struct Stretch {
    std::uint32_t batch = 0, from = 0, count = 0;
    std::vector<Placed> placed;
};
struct Keyed {
    std::uint32_t key = 0;
    const Placed* placed = nullptr;
};
// What placing works in, kept from a draw to the next.
struct Sorting {
    std::vector<Stretch> runs;  // the first so many are a draw's; the others keep their room
    std::vector<Keyed>   keyed, other;
    std::vector<Placed>  out;
};

// Every particle in front of the eye, the farthest first, on a picture `width` × `height`; `moment`: laid along its way.
// Into `into.out`.
void place(std::span<const Batch> batches, const scene::View& view, const std::optional<Moment>& moment, int width, int height, Sorting& into) {
    // By runs of each batch, a run a thread's; then put end to end as they come.
    std::vector<Stretch>& runs = into.runs;
    std::size_t taken = 0;
    for (std::uint32_t batch = 0; batch < batches.size(); ++batch)
        for (std::size_t from = 0; from < batches[batch].particles.size(); from += together) {
            if (taken == runs.size()) runs.emplace_back();
            Stretch& run = runs[taken++];
            run.batch = batch, run.from = static_cast<std::uint32_t>(from), run.count = static_cast<std::uint32_t>(std::min(together, batches[batch].particles.size() - from));
            run.placed.clear();
        }
    mesh::in_parallel(taken, 0, [&](std::size_t which) {
        Stretch& run = runs[which];
        const Batch& batch = batches[run.batch];
        const bool goes = batch.first.size() == batch.particles.size() && batch.last.size() == batch.particles.size();
        run.placed.reserve(run.count);
        for (std::uint32_t index = run.from; index < run.from + run.count; ++index) {
            const float put = goes ? put_from(-math::point(view.view, batch.particles[index].at).z, view.projection, width, height) : 0;
            const auto then = [&](float at) { return goes ? at_of(batch.first[index], batch.particles[index], batch.last[index], at, put) : batch.particles[index]; };
            const Particle one = then(moment ? moment->at : 0.5f);
            if (!(one.size > 0)) continue;
            const Vec3 now = math::point(view.view, one.at);
            const Laid laid = moment ? laid_along(now, math::point(moment->seen_before ? moment->seen_before->view : view.view, then(moment->before).at), one.size, view.projection, width, height) : Laid{};
            const auto share = 1 / static_cast<float>(laid.count);
            const auto cos_turn = static_cast<float>(math::det::cos(one.turn)), sin_turn = static_cast<float>(math::det::sin(one.turn));
            for (std::uint32_t each = 0; each < laid.count; ++each) {
                const Vec3 middle = laid.count == 1 ? now : now + laid.way * ((static_cast<float>(each) + 0.5f) * share - 0.5f);
                if (!(middle.z < 0)) continue;
                run.placed.push_back({middle, one.size * 0.5f, cos_turn, sin_turn, -middle.z, run.batch, index, {one.colour.x * share, one.colour.y * share, one.colour.z * share, one.colour.w * share}});
            }
        }
    });
    // The farthest first; at one distance, in the batches' order. A distance is above 0, so its bits are in its order:
    // they are sorted a byte at a time, from the last, each pass keeping what came before among equals.
    std::vector<Keyed>&other = into.other, &keyed = into.keyed;
    keyed.clear();
    for (std::size_t which = 0; which < taken; ++which)
        for (const Placed& one : runs[which].placed) keyed.push_back({~std::bit_cast<std::uint32_t>(one.distance), &one});
    other.resize(keyed.size());
    for (int shift = 0; shift < 32; shift += 8) {
        std::array<std::size_t, 256> begins{};
        for (const Keyed& one : keyed) ++begins[one.key >> shift & 0xffu];
        std::size_t next = 0;
        for (std::size_t& count : begins) next += std::exchange(count, next);
        for (const Keyed& one : keyed) other[begins[one.key >> shift & 0xffu]++] = one;
        keyed.swap(other);
    }
    std::vector<Placed>& out = into.out;
    out.resize(keyed.size());
    mesh::in_parallel((out.size() + together - 1) / together, 0, [&](std::size_t run) {
        for (std::size_t at = run * together; at < std::min(out.size(), (run + 1) * together); ++at) out[at] = *keyed[at].placed;
    });
}

// The share of the pixel at (x, y) the grain's laid square covers, times how much it covers.
float laid_at(const Grain& grain, int x, int y) noexcept {
    const float across = std::min(grain.x + grain.half, static_cast<float>(x) + 1) - std::max(grain.x - grain.half, static_cast<float>(x));
    const float down = std::min(grain.y + grain.half, static_cast<float>(y) + 1) - std::max(grain.y - grain.half, static_cast<float>(y));
    return across > 0 && down > 0 ? grain.cover * across * down : 0.0f;
}

// The pixels a particle's square can reach, and how many texels of its sprite a pixel covers; none: the first above the last.
struct Reach {
    int   first_x = 0, last_x = -1, first_y = 0, last_y = -1;
    float footprint = 1;
};
Reach reach_of(const Placed& one, const Batch& batch, const Grain& grain, const Mat4& to_clip, int width, int height, float pixels_a_unit) noexcept {
    // Its four corners' places on the screen.
    float low_x = std::numeric_limits<float>::max(), low_y = low_x, high_x = std::numeric_limits<float>::lowest(), high_y = high_x;
    for (const auto& [across, up] : {std::pair{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}}) {
        const float right = (across * one.cos_turn - up * one.sin_turn) * one.half, above = (across * one.sin_turn + up * one.cos_turn) * one.half;
        const Vec4 clip = to_clip * Vec4{one.middle.x + right, one.middle.y + above, one.middle.z, 1};
        if (!(clip.w > 0)) return {};
        const float x = (clip.x / clip.w * 0.5f + 0.5f) * static_cast<float>(width), y = (0.5f - clip.y / clip.w * 0.5f) * static_cast<float>(height);
        low_x = std::min(low_x, x), high_x = std::max(high_x, x), low_y = std::min(low_y, y), high_y = std::max(high_y, y);
    }
    if (grain.spot < 1) low_x = std::min(low_x, grain.x - grain.half), high_x = std::max(high_x, grain.x + grain.half), low_y = std::min(low_y, grain.y - grain.half), high_y = std::max(high_y, grain.y + grain.half);
    Reach out{std::max(0, static_cast<int>(std::floor(low_x))), std::min(width - 1, static_cast<int>(std::ceil(high_x))), std::max(0, static_cast<int>(std::floor(low_y))),
              std::min(height - 1, static_cast<int>(std::ceil(high_y))), 1};
    if (out.first_x > out.last_x || out.first_y > out.last_y) return {};
    // Texels of the sprite a pixel covers: its width over the particle's width in pixels.
    const float across_pixels = 2 * one.half * pixels_a_unit / one.distance;
    if (batch.sprite && across_pixels > 0) out.footprint = static_cast<float>(batch.sprite->width) / across_pixels;
    return out;
}

// What a pixel's particles all ask of it, worked out once: the eye's way through its middle, and how far the surface
// behind them is along that way (below 0: not yet asked; 0: there is none).
struct Seen {
    Vec3  along;
    float length = 0;  // of `along`
    float surface = -1;
    bool  asked = false;
};

}  // namespace

struct Room::Held {
    Sorting                                 placing;
    std::vector<std::size_t>                begins;  // each batch's first, among all the particles
    std::vector<std::uint8_t>               reached;
    std::vector<mesh::Texture::Seen>        wholes;
    std::vector<Reach>                      reaches;
    std::vector<Grain>                      grains;
    std::vector<std::vector<std::uint32_t>> bins;    // the particles of each band of rows
    std::vector<std::uint64_t>              pixels;  // of each band
    std::vector<std::vector<Seen>>          seen;    // a band's pixels, one for each at work at once
};
Room::Room() : held_(std::make_unique<Held>()) {}
Room::~Room() = default;
Room::Room(Room&& other) noexcept = default;
Room& Room::operator=(Room&& other) noexcept = default;

mesh::Texture::Seen whole_of(const Batch& batch) noexcept {
    // The round spot's mean over its square: whole to half its radius and smooth to nothing at its edge, 0.575 of the disc.
    if (!batch.sprite) return {{1, 1, 1}, 0.575f * std::numbers::pi_v<float> / 4};
    return batch.sprite->seen_at({0.5f, 0.5f}, static_cast<float>(std::max(batch.sprite->width, batch.sprite->height)));  // its smallest size: the mean
}

float put_from(float off, const Mat4& projection, int width, int height) noexcept {
    const float tall = std::abs(projection.at(1, 1)) * static_cast<float>(height) * 0.5f;  // pixels, of a unit seen from a unit off
    return off > 0 && tall > 0 ? put_there * static_cast<float>(width) / tall * off : std::numeric_limits<float>::max();
}

Particle at_of(const Particle& first, const Particle& middle, const Particle& last, float at, float put) noexcept {
    const bool begun = at < 0.5f;
    const Particle& from = begun ? first : middle;
    const Particle& to = begun ? middle : last;
    float part = begun ? at * 2 : at * 2 - 1;
    Particle out = from;
    const float before = math::length(middle.at - first.at), after = math::length(last.at - middle.at);
    const bool  at_once = before > put ? after * 4 < before : after > put && before * 4 < after;  // in the longer of the two
    if (at_once && begun == (before > after)) part = part < 0.5f ? 0.0f : 1.0f;
    // A curve of the second degree through the three is off the straight way from one to the next by its bend · part (1 − part) / 2.
    // Taken whole while the bend is small beside the way itself, and not at all where all of the way is on one side of the
    // middle: one that sets out then does not first go back.
    const Vec3  bend = first.at + last.at - middle.at * 2;
    const float gone = before + after, bent = math::length(bend);
    const float whole = gone > 0 && !at_once ? 1 - bent * bent / (gone * gone) : 0;
    out.at = from.at + (to.at - from.at) * part - bend * (part * (1 - part) * 0.5f * whole);
    out.size = from.size + (to.size - from.size) * part, out.turn = from.turn + (to.turn - from.turn) * part;
    out.colour = {from.colour.x + (to.colour.x - from.colour.x) * part, from.colour.y + (to.colour.y - from.colour.y) * part, from.colour.z + (to.colour.z - from.colour.z) * part,
                  from.colour.w + (to.colour.w - from.colour.w) * part};
    return out;
}

Laid laid_along(Vec3 now, Vec3 then, float size, const Mat4& projection, int width, int height) noexcept {
    if (!(now.z < 0) || !(then.z < 0)) return {};
    const float tall = std::abs(projection.at(1, 1)) * static_cast<float>(height) * 0.5f;  // pixels, of a unit seen from a unit off
    const float across = now.x / -now.z - then.x / -then.z, up = now.y / -now.z - then.y / -then.z, gone = tall * std::sqrt(across * across + up * up);
    if (!(gone < static_cast<float>(width) * put_there)) return {};
    const float count = std::ceil(gone / std::max(1.0f, laid_apart * size * tall / -now.z));
    return count > 1 ? Laid{static_cast<std::uint32_t>(count), now - then} : Laid{};
}

Grain grain_of(Vec3 middle, float half, float cover, const mlibs::math::Mat4& projection, int width, int height) noexcept {
    const Vec4 centre = projection * Vec4{middle.x, middle.y, middle.z, 1}, side = projection * Vec4{middle.x + half, middle.y, middle.z, 1};
    if (!(centre.w > 0) || !(side.w > 0)) return {};
    Grain out;
    out.x = (centre.x / centre.w * 0.5f + 0.5f) * static_cast<float>(width), out.y = (0.5f - centre.y / centre.w * 0.5f) * static_cast<float>(height);
    out.radius = std::abs((side.x / side.w * 0.5f + 0.5f) * static_cast<float>(width) - out.x);
    const float past = std::clamp((out.radius - spot_from) / (spot_whole - spot_from), 0.0f, 1.0f);
    out.spot = past * past * (3 - 2 * past);
    if (out.spot >= 1) return out;
    // As much of it as the shape has, `cover` of a square two radii on a side; laid as a square of that area, or of a pixel.
    const float area = cover * 4 * out.radius * out.radius, across = std::max(std::sqrt(area), 1.0f);
    out.half = across / 2, out.cover = area / (across * across);
    return out;
}

Drawn draw(std::span<const Batch> batches, const scene::View& view, mesh::Targets& frame, const std::optional<Moment>& moment) {
    Room room;
    return draw(batches, view, frame, moment, room);
}

Drawn draw(std::span<const Batch> batches, const scene::View& view, mesh::Targets& frame, const std::optional<Moment>& moment, Room& room) {
    Drawn out;
    Room::Held& kept = *room.held_;
    const std::optional<Mat4> inverse = math::inverse(view.projection);
    if (!inverse || frame.width <= 0 || frame.height <= 0) return out;
    const Rays rays{*inverse, frame.width, frame.height};
    const Mat4 to_clip = view.projection;
    place(batches, view, moment, frame.width, frame.height, kept.placing);
    const std::vector<Placed>& placed = kept.placing.out;
    std::vector<std::size_t>& begins = kept.begins;
    begins.clear();
    std::size_t all = 0;
    for (const Batch& batch : batches) begins.push_back(all), all += batch.particles.size();
    std::vector<std::uint8_t>& reached = kept.reached;  // the particles something of which is in the frame
    reached.assign(all, 0);
    const bool deep = frame.depth.size() == static_cast<std::size_t>(frame.width) * static_cast<std::size_t>(frame.height);
    const float pixels_a_unit = std::abs(view.projection.at(1, 1)) * static_cast<float>(frame.height) * 0.5f;  // at a distance of 1
    std::vector<mesh::Texture::Seen>& wholes = kept.wholes;
    wholes.resize(batches.size());
    for (std::size_t batch = 0; batch < batches.size(); ++batch) wholes[batch] = whole_of(batches[batch]);
    std::vector<Reach>& reaches = kept.reaches;
    std::vector<Grain>& grains = kept.grains;
    reaches.assign(placed.size(), {}), grains.assign(placed.size(), {});
    mesh::in_parallel((placed.size() + together - 1) / together, 0, [&](std::size_t run) {
        for (std::size_t at = run * together; at < std::min(placed.size(), (run + 1) * together); ++at) {
            grains[at] = grain_of(placed[at].middle, placed[at].half, wholes[placed[at].batch].cover, to_clip, frame.width, frame.height);
            reaches[at] = reach_of(placed[at], batches[placed[at].batch], grains[at], to_clip, frame.width, frame.height, pixels_a_unit);
        }
    });
    // Rows are shared among threads in bands: what is of a pixel is its band's, the farthest particle first.
    const auto bands = static_cast<std::size_t>((frame.height + band_rows - 1) / band_rows);
    std::vector<std::vector<std::uint32_t>>& bins = kept.bins;
    if (bins.size() < bands) bins.resize(bands);  // never less: each keeps its room
    for (std::vector<std::uint32_t>& bin : bins) bin.clear();
    for (std::uint32_t at = 0; at < placed.size(); ++at) {
        const Reach& reach = reaches[at];
        if (reach.first_x > reach.last_x) continue;
        reached[begins[placed[at].batch] + placed[at].index] = 1;
        for (int band = reach.first_y / band_rows; band <= reach.last_y / band_rows; ++band) bins[static_cast<std::size_t>(band)].push_back(at);
    }
    out.particles = static_cast<std::uint32_t>(all), out.outside = static_cast<std::uint32_t>(std::ranges::count(reached, std::uint8_t{0}));
    std::vector<std::uint64_t>& pixels = kept.pixels;
    pixels.assign(bands, 0);
    // As many hands as the machine has, each with its own room for a band's pixels, taking bands till none is left.
    const std::size_t hands = std::min<std::size_t>(std::max(1u, std::thread::hardware_concurrency()), bands);
    if (kept.seen.size() < hands) kept.seen.resize(hands);
    for (std::size_t hand = 0; hand < hands; ++hand) kept.seen[hand].reserve(static_cast<std::size_t>(frame.width) * band_rows);
    std::atomic<std::size_t> next{0};
    const auto draw_band = [&](std::size_t band, std::vector<Seen>& seen) {
        if (bins[band].empty()) return;
        const int top = static_cast<int>(band) * band_rows, bottom = std::min(frame.height - 1, top + band_rows - 1);
        seen.assign(static_cast<std::size_t>(frame.width) * static_cast<std::size_t>(bottom - top + 1), Seen{});
        for (const std::uint32_t at : bins[band]) {
            const Placed& one = placed[at];
            const Reach& reach = reaches[at];
            const Batch& batch = batches[one.batch];
            const Grain& grain = grains[at];
            const mesh::Texture::Seen& whole = wholes[one.batch];
            const Vec3 tint{one.colour.x, one.colour.y, one.colour.z};
            for (int y = std::max(reach.first_y, top); y <= std::min(reach.last_y, bottom); ++y)
                for (int x = reach.first_x; x <= reach.last_x; ++x) {
                    const float middle_x = static_cast<float>(x) + 0.5f, middle_y = static_cast<float>(y) + 0.5f;
                    Seen& here = seen[static_cast<std::size_t>(y - top) * static_cast<std::size_t>(frame.width) + static_cast<std::size_t>(x)];
                    if (!here.asked) here.along = along_of(rays, middle_x, middle_y), here.length = math::length(here.along), here.asked = true;
                    const std::optional<Met> met = on_square(here.along, here.length, one);
                    if (!met) continue;
                    Shape shape = shape_at(batch, met->at, reach.footprint);  // nothing outside the square
                    if (grain.spot < 1) {
                        const float laid = laid_at(grain, x, y) * (1 - grain.spot);
                        shape.light = shape.light * grain.spot + whole.light * laid;
                        shape.cover = shape.cover * grain.spot + laid;
                    }
                    if (!(shape.cover > 0)) continue;
                    const std::size_t pixel = static_cast<std::size_t>(y) * static_cast<std::size_t>(frame.width) + static_cast<std::size_t>(x);
                    // Faded by how near it is to what is behind it here, along the eye's ray.
                    float fade = 1;
                    if (deep) {
                        if (here.surface < 0) {
                            here.surface = 0;
                            const Vec4 surface = rays.through(middle_x, middle_y, frame.depth[pixel]);
                            if (surface.w != 0) {
                                const float behind = math::length(Vec3{surface.x / surface.w, surface.y / surface.w, surface.z / surface.w});  // how far the surface is
                                if (std::isfinite(behind) && behind > 0) here.surface = behind;
                            }
                        }
                        if (here.surface > 0) {
                            const float gap = here.surface - met->far;
                            fade = batch.soft > 0 ? std::clamp(gap / batch.soft, 0.0f, 1.0f) : (gap > 0 ? 1.0f : 0.0f);
                        }
                    }
                    if (!(fade > 0)) continue;
                    ++pixels[band];
                    const Vec3 given = math::scaled(shape.light, tint) * fade;
                    if (batch.blend == Blend::add) {
                        frame.light[pixel] = frame.light[pixel] + given;
                    } else {
                        const float hides = std::clamp(one.colour.w * shape.cover * fade, 0.0f, 1.0f);
                        frame.light[pixel] = frame.light[pixel] * (1 - hides) + given * one.colour.w;
                        if (pixel < frame.clear.size()) frame.clear[pixel] *= 1 - hides;
                    }
                }
        }
    };
    mesh::in_parallel(hands, 0, [&](std::size_t hand) {
        for (std::size_t band = next.fetch_add(1); band < bands; band = next.fetch_add(1)) draw_band(band, kept.seen[hand]);
    });
    for (const std::uint64_t of_band : pixels) out.pixels += of_band;
    return out;
}

std::optional<Picked> pick(std::span<const Batch> batches, const scene::View& view, float x, float y, int width, int height) {
    const std::optional<Mat4> inverse = math::inverse(view.projection);
    if (!inverse || width <= 0 || height <= 0) return std::nullopt;
    const Rays rays{*inverse, width, height};
    Sorting placing;
    place(batches, view, {}, width, height, placing);
    const std::vector<Placed>& placed = placing.out;
    const float pixels_a_unit = std::abs(view.projection.at(1, 1)) * static_cast<float>(height) * 0.5f;
    // The nearest last: the list is farthest first.
    for (auto one = placed.rbegin(); one != placed.rend(); ++one) {
        const Batch& batch = batches[one->batch];
        const Vec3 along = along_of(rays, x, y);
        const std::optional<Met> met = on_square(along, math::length(along), *one);
        if (!met) continue;
        // A small one is where it is laid.
        const Grain grain = grain_of(one->middle, one->half, whole_of(batch).cover, view.projection, width, height);
        if (grain.spot < 0.5f) {
            if (std::abs(x - grain.x) <= grain.half && std::abs(y - grain.y) <= grain.half && grain.cover > 0)
                return Picked{batch.id, batch.particles[one->index].id, met->far};
            continue;
        }
        const float across_pixels = 2 * one->half * pixels_a_unit / one->distance;
        const float footprint = batch.sprite && across_pixels > 0 ? static_cast<float>(batch.sprite->width) / across_pixels : 1;
        if (shape_at(batch, met->at, footprint).cover > 0.5f) return Picked{batch.id, batch.particles[one->index].id, met->far};
    }
    return std::nullopt;
}

}  // namespace mrender::particle
